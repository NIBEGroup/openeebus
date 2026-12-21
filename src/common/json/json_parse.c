/*
 * Copyright 2025 NIBE AB
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
/**
 * @file
 * @brief Lightweight recursive-descent JSON parser utilities implementation.
 */

#include "src/common/json/json_parse.h"

#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "src/common/eebus_errors.h"
#include "src/common/eebus_malloc.h"

#define JSON_VALIDATE_MAX_DEPTH 32

static const char* JsonParseSkipString(const char* s);
static bool ParseHex4(const char* s, uint32_t* cp_out);
static int ValidateEscape(const char* p, uint32_t* cp_out);
static bool CopyEscape(const char** src_p, char** dst_p);
static const char* ValidateString(const char* s);
static const char* ValidateValueDepth(const char* s, int depth);
static const char* ValidateObjectDepth(const char* s, int depth);
static const char* ValidateArrayDepth(const char* s, int depth);
static EebusError JsonParseFindKeyInObject(const char* s, const char* key, const char** value_start_out);

// Skip a JSON string starting at the opening '"'; return char after closing '"'.
static const char* JsonParseSkipString(const char* s) {
  if (*s != '"') {
    return NULL;
  }

  ++s;
  while (*s && *s != '"') {
    if (*s == '\\') {
      ++s;
      if (!*s) {
        return NULL;
      }
    }

    ++s;
  }

  return (*s == '"') ? s + 1 : NULL;
}

static bool ParseHex4(const char* s, uint32_t* cp_out) {
  uint32_t cp = 0;
  for (int i = 0; i < 4; ++i) {
    const char c = s[i];
    uint32_t nibble;
    if (c >= '0' && c <= '9') {
      nibble = (uint32_t)(c - '0');
    } else if (c >= 'a' && c <= 'f') {
      nibble = (uint32_t)(c - 'a' + 10);
    } else if (c >= 'A' && c <= 'F') {
      nibble = (uint32_t)(c - 'A' + 10);
    } else {
      return false;
    }

    cp = (cp << 4) | nibble;
  }

  *cp_out = cp;
  return true;
}

// Validates the character(s) after a backslash.  On success returns the number
// of characters to advance past the escape character (5 for \uXXXX, 1 for any
// other valid single-char escape); on failure returns -1.
static int ValidateEscape(const char* p, uint32_t* cp_out) {
  if (*p == 'u') {
    if (!p[1] || !p[2] || !p[3] || !p[4] || !ParseHex4(p + 1, cp_out)) {
      return -1;
    }

    return 5;
  }

  if (*p != '"' && *p != '\\' && *p != '/' && *p != 'b' && *p != 'f' && *p != 'n' && *p != 'r' && *p != 't') {
    return -1;
  }

  return 1;
}

// Decodes one escape sequence whose first character (the byte after '\') is at
// *src_p, writes the decoded byte(s) to *dst_p, and advances both pointers
// past the consumed input / written output.  Returns false for an unrecognised
// escape; the caller is responsible for freeing any in-progress buffer.
static bool CopyEscape(const char** src_p, char** dst_p) {
  const char* src = *src_p;
  char* dst       = *dst_p;

  switch (*src) {
    case '"':
    case '\\':
    case '/': *dst++ = *src; break;
    case 'n': *dst++ = '\n'; break;
    case 'r': *dst++ = '\r'; break;
    case 't': *dst++ = '\t'; break;
    case 'b': *dst++ = '\b'; break;
    case 'f': *dst++ = '\f'; break;
    case 'u': {
      uint32_t cp;
      ParseHex4(src + 1, &cp);  // already validated in counting pass
      if (cp <= 0x7Fu) {
        *dst++ = (char)cp;
      } else if (cp <= 0x7FFu) {
        *dst++ = (char)(0xC0u | (cp >> 6));
        *dst++ = (char)(0x80u | (cp & 0x3Fu));
      } else {
        *dst++ = (char)(0xE0u | (cp >> 12));
        *dst++ = (char)(0x80u | ((cp >> 6) & 0x3Fu));
        *dst++ = (char)(0x80u | (cp & 0x3Fu));
      }

      src += 4;  // skip 4 hex digits; src + 1 below advances past 'u'
      break;
    }

    default: return false;
  }

  *src_p = src + 1;
  *dst_p = dst;
  return true;
}

static const char* ValidateString(const char* s) {
  if (*s != '"') {
    return NULL;
  }

  const char* p = s + 1;
  while (*p && *p != '"') {
    if (*p == '\\') {
      ++p;
      if (!*p) {
        return NULL;
      }

      uint32_t cp;
      const int advance = ValidateEscape(p, &cp);
      if (advance < 0) {
        return NULL;
      }

      if (advance > 1) {
        p += advance;
        continue;
      }
    }

    if ((unsigned char)*p < 0x20u) {
      return NULL;
    }

    ++p;
  }

  return (*p == '"') ? p + 1 : NULL;
}

static const char* ValidateValueDepth(const char* s, int depth) {
  if (depth >= JSON_VALIDATE_MAX_DEPTH) {
    return NULL;
  }

  const char* ps = JsonParseSkipWhitespace(s);
  if (!*ps) {
    return NULL;
  }

  if (*ps == '"') {
    return ValidateString(ps);
  }

  if (*ps == '{') {
    return ValidateObjectDepth(ps, depth);
  }

  if (*ps == '[') {
    return ValidateArrayDepth(ps, depth);
  }

  if (strncmp(ps, "true", 4) == 0 && JsonIsDelimiter(ps[4])) {
    return ps + 4;
  }

  if (strncmp(ps, "false", 5) == 0 && JsonIsDelimiter(ps[5])) {
    return ps + 5;
  }

  if (strncmp(ps, "null", 4) == 0 && JsonIsDelimiter(ps[4])) {
    return ps + 4;
  }

  if (*ps == '-' || (*ps >= '0' && *ps <= '9')) {
    // RFC 8259: [ "-" ] ( "0" | digit1-9 *digit ) [ "." 1*digit ] [ ("e"/"E") ["+"/"-"] 1*digit ]
    if (*ps == '-') {
      ++ps;
    }

    if (*ps == '0') {
      ++ps;
    } else if (*ps >= '1' && *ps <= '9') {
      while (*ps >= '0' && *ps <= '9') {
        ++ps;
      }
    } else {
      return NULL;
    }

    if (*ps == '.') {
      ++ps;
      if (*ps < '0' || *ps > '9') {
        return NULL;
      }

      while (*ps >= '0' && *ps <= '9') {
        ++ps;
      }
    }

    if (*ps == 'e' || *ps == 'E') {
      ++ps;
      if (*ps == '+' || *ps == '-') {
        ++ps;
      }

      if (*ps < '0' || *ps > '9') {
        return NULL;
      }

      while (*ps >= '0' && *ps <= '9') {
        ++ps;
      }
    }

    return ps;
  }

  return NULL;
}

static const char* ValidateObjectDepth(const char* s, int depth) {
  const char* ps = JsonParseSkipWhitespace(s + 1);
  bool first     = true;

  while (*ps && *ps != '}') {
    if (!first) {
      if (*ps != ',') {
        return NULL;
      }

      ps = JsonParseSkipWhitespace(ps + 1);
      if (*ps == '}') {
        return NULL;  // trailing comma
      }
    }

    first = false;

    if (*ps != '"') {
      return NULL;
    }

    const char* const after_key = JsonParseSkipString(ps);
    if (!after_key) {
      return NULL;
    }

    ps = JsonParseSkipWhitespace(after_key);
    if (*ps != ':') {
      return NULL;
    }

    ps = JsonParseSkipWhitespace(ps + 1);
    ps = ValidateValueDepth(ps, depth + 1);
    if (!ps) {
      return NULL;
    }

    ps = JsonParseSkipWhitespace(ps);
  }

  return (*ps == '}') ? ps + 1 : NULL;
}

static const char* ValidateArrayDepth(const char* s, int depth) {
  const char* ps = JsonParseSkipWhitespace(s + 1);
  bool first     = true;

  while (*ps && *ps != ']') {
    if (!first) {
      if (*ps != ',') {
        return NULL;
      }

      ps = JsonParseSkipWhitespace(ps + 1);
      if (*ps == ']') {
        return NULL;  // trailing comma
      }
    }

    first = false;

    ps = ValidateValueDepth(ps, depth + 1);
    if (!ps) {
      return NULL;
    }

    ps = JsonParseSkipWhitespace(ps);
  }

  return (*ps == ']') ? ps + 1 : NULL;
}

// Search for key in a single JSON object { "k": val, ... }.
// s must point to '{'.
// Sets *value_start_out to value start when found, leaves it unchanged when absent.
// Returns kEebusErrorOk or kEebusErrorParse.
static EebusError JsonParseFindKeyInObject(const char* s, const char* key, const char** value_start_out) {
  if (*s != '{') {
    return kEebusErrorParse;
  }

  const char* ps          = JsonParseSkipWhitespace(s + 1);
  const char* found_value = NULL;
  bool first              = true;

  while (*ps && *ps != '}') {
    if (!first) {
      if (*ps != ',') {
        return kEebusErrorParse;
      }

      ps = JsonParseSkipWhitespace(ps + 1);
      if (*ps == '}') {
        return kEebusErrorParse;  // trailing comma
      }
    }

    first = false;

    // Parse key
    if (*ps != '"') {
      return kEebusErrorParse;
    }

    const char* const key_start = ps + 1;
    const char* const after_key = JsonParseSkipString(ps);
    if (!after_key) {
      return kEebusErrorParse;
    }

    const size_t key_len = (size_t)(after_key - key_start) - 1u;  // Exclude closing '"'

    ps = JsonParseSkipWhitespace(after_key);
    if (*ps != ':') {
      return kEebusErrorParse;
    }

    ps = JsonParseSkipWhitespace(ps + 1);

    if (JsonParseKeyEquals(key_start, key_len, key)) {
      found_value = ps;
    }

    // Always skip the value to validate it and advance past it
    ps = JsonParseSkipValue(ps);
    if (!ps) {
      return kEebusErrorParse;
    }

    ps = JsonParseSkipWhitespace(ps);
  }

  if (*ps != '}') {
    return kEebusErrorParse;
  }

  *value_start_out = found_value;
  return kEebusErrorOk;
}

const char* JsonParseSkipWhitespace(const char* s) {
  while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') {
    ++s;
  }

  return s;
}

const char* JsonParseSkipValue(const char* s) {
  const char* ps = JsonParseSkipWhitespace(s);
  if (!*ps) {
    return NULL;
  }

  if (*ps == '"') {
    return JsonParseSkipString(ps);
  }

  if (*ps == '[' || *ps == '{') {
    char stack[32];
    int depth      = 0;
    stack[depth++] = (*ps == '[') ? ']' : '}';
    ++ps;

    while (*ps && depth > 0) {
      if (*ps == '"') {
        ps = JsonParseSkipString(ps);
        if (!ps) {
          return NULL;
        }

        continue;
      }

      if (*ps == '[' || *ps == '{') {
        if (depth >= (int)(sizeof(stack))) {
          return NULL;
        }

        stack[depth++] = (*ps == '[') ? ']' : '}';
      } else if (*ps == ']' || *ps == '}') {
        if (stack[depth - 1] != *ps) {
          return NULL;
        }

        --depth;
      }

      ++ps;
    }

    return (depth == 0) ? ps : NULL;
  }

  if (strncmp(ps, "true", 4) == 0 && JsonIsDelimiter(ps[4])) {
    return ps + 4;
  }

  if (strncmp(ps, "false", 5) == 0 && JsonIsDelimiter(ps[5])) {
    return ps + 5;
  }

  if (strncmp(ps, "null", 4) == 0 && JsonIsDelimiter(ps[4])) {
    return ps + 4;
  }

  // Number
  if (*ps == '-' || (*ps >= '0' && *ps <= '9')) {
    while (*ps == '-' || *ps == '+' || (*ps >= '0' && *ps <= '9') || *ps == '.' || *ps == 'e' || *ps == 'E') {
      ++ps;
    }

    return ps;
  }

  return NULL;
}

char* JsonParseString(const char* s, const char** end) {
  if (*s != '"') {
    return NULL;
  }

  const char* p   = s + 1;
  bool has_escape = false;
  size_t raw_len  = 0;

  while (*p && *p != '"') {
    if (*p == '\\') {
      has_escape = true;
      ++p;
      if (!*p) {
        return NULL;
      }

      uint32_t cp       = 0;
      const int advance = ValidateEscape(p, &cp);
      if (advance < 0) {
        return NULL;
      }

      if (advance > 1) {
        raw_len += (cp <= 0x7Fu) ? 1u : (cp <= 0x7FFu) ? 2u : 3u;
        p += advance;
        continue;
      }
    }

    if ((unsigned char)*p < 0x20u) {
      return NULL;
    }

    ++raw_len;
    ++p;
  }

  if (*p != '"') {
    return NULL;
  }

  char* const out = (char*)EEBUS_MALLOC(raw_len + 1);
  if (!out) {
    return NULL;
  }

  if (!has_escape) {
    memcpy(out, s + 1, raw_len);
    out[raw_len] = '\0';
  } else {
    const char* src = s + 1;
    char* dst       = out;
    while (*src && *src != '"') {
      if (*src != '\\') {
        if ((unsigned char)*src < 0x20u) {
          EEBUS_FREE(out);
          return NULL;
        }

        *dst++ = *src++;
        continue;
      }

      ++src;
      if (!CopyEscape(&src, &dst)) {
        EEBUS_FREE(out);
        return NULL;
      }
    }

    *dst = '\0';
  }

  *end = p + 1;
  return out;
}

EebusError JsonParseInteger(const char* s, const char** end, int64_t* out) {
  if (*s == '+') {
    return kEebusErrorParse;
  }

  char* after       = NULL;
  errno             = 0;
  const long long v = strtoll(s, &after, 10);
  if ((after == s) || (errno == ERANGE)) {
    return kEebusErrorParse;
  }

  if (!JsonIsDelimiter(*after)) {
    return kEebusErrorParse;
  }

  *out = (int64_t)v;
  *end = after;
  return kEebusErrorOk;
}

EebusError JsonParseBool(const char* s, const char** end, bool* out) {
  if (strncmp(s, "true", 4) == 0 && JsonIsDelimiter(s[4])) {
    *out = true;
    *end = s + 4;
    return kEebusErrorOk;
  }

  if (strncmp(s, "false", 5) == 0 && JsonIsDelimiter(s[5])) {
    *out = false;
    *end = s + 5;
    return kEebusErrorOk;
  }

  return kEebusErrorParse;
}

bool JsonParseKeyEquals(const char* raw, size_t raw_len, const char* name) {
  return (strlen(name) == raw_len) && (strncmp(raw, name, raw_len) == 0);
}

const char* JsonParseValidateValue(const char* s) {
  return ValidateValueDepth(s, 0);
}

EebusError JsonParseFindKey(const char* s, const char* key, const char** value_start_out) {
  const char* ps   = JsonParseSkipWhitespace(s);
  *value_start_out = NULL;

  if (*ps == '{') {
    return JsonParseFindKeyInObject(ps, key, value_start_out);
  }

  if (*ps == '[') {
    // Sequence array: each element is a single-key object {"k": v}
    ps         = JsonParseSkipWhitespace(ps + 1);
    bool first = true;
    while (*ps && *ps != ']') {
      if (!first) {
        if (*ps != ',') {
          return kEebusErrorParse;
        }

        ps = JsonParseSkipWhitespace(ps + 1);
        if (*ps == ']') {
          return kEebusErrorParse;  // trailing comma
        }
      }

      first = false;

      if (*ps != '{') {
        return kEebusErrorParse;
      }

      if (*value_start_out == NULL) {
        EebusError ret = JsonParseFindKeyInObject(ps, key, value_start_out);
        if (ret != kEebusErrorOk) {
          return ret;
        }
      }

      ps = JsonParseSkipValue(ps);
      if (!ps) {
        return kEebusErrorParse;
      }

      ps = JsonParseSkipWhitespace(ps);
    }

    if (*ps != ']') {
      return kEebusErrorParse;
    }

    return kEebusErrorOk;
  }

  return kEebusErrorParse;
}
