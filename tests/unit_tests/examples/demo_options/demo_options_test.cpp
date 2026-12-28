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
 * @brief Demo applications command line options unit tests
 */

#include "examples/common/demo_options.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

/** The result of the parsing; the strings are copied, because the options point into the arguments */
struct Parsed {
  bool ok = false;
  std::string role;
  std::string serial;
};

// Parses "demo <port> <ski> <cert> <pkey> <args...>": the options start at index 5
Parsed Parse(const std::vector<std::string>& args) {
  std::vector<std::string> storage = {"demo", "4710", "ski", "cert.pem", "key.pem"};
  storage.insert(storage.end(), args.begin(), args.end());

  std::vector<char*> argv;
  for (std::string& arg : storage) {
    argv.push_back(&arg[0]);
  }

  DemoOptions options;
  Parsed parsed;
  parsed.ok     = DemoOptionsParse(static_cast<int>(argv.size()), argv.data(), 5, &options);
  parsed.role   = options.role;
  parsed.serial = options.serial;
  return parsed;
}

}  // namespace

TEST(DemoOptionsTest, UsesTheDefaultsWithoutOptions) {
  const Parsed parsed = Parse({});

  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.role, "auto");
  EXPECT_EQ(parsed.serial, "123456789");
}

TEST(DemoOptionsTest, ParsesTheOptionsInAnyOrder) {
  Parsed parsed = Parse({"--role", "server", "--serial", "ABC-123_x"});
  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.role, "server");
  EXPECT_EQ(parsed.serial, "ABC-123_x");

  parsed = Parse({"--serial", "987654321", "--role", "client"});
  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.role, "client");
  EXPECT_EQ(parsed.serial, "987654321");
}

TEST(DemoOptionsTest, KeepsTheDefaultOfTheOptionThatIsNotGiven) {
  Parsed parsed = Parse({"--serial", "42"});
  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.role, "auto");
  EXPECT_EQ(parsed.serial, "42");

  parsed = Parse({"--role", "client"});
  ASSERT_TRUE(parsed.ok);
  EXPECT_EQ(parsed.role, "client");
  EXPECT_EQ(parsed.serial, "123456789");
}

TEST(DemoOptionsTest, RejectsAnInvalidRole) {
  EXPECT_FALSE(Parse({"--role", "master"}).ok);
  EXPECT_FALSE(Parse({"--role", ""}).ok);
  EXPECT_FALSE(Parse({"--role", "Auto"}).ok);
}

TEST(DemoOptionsTest, RejectsAnInvalidSerial) {
  EXPECT_FALSE(Parse({"--serial", ""}).ok);
  EXPECT_FALSE(Parse({"--serial", "12:34"}).ok);
  EXPECT_FALSE(Parse({"--serial", "12 34"}).ok);
  EXPECT_FALSE(Parse({"--serial", std::string(DEMO_SERIAL_MAX_LEN + 1, '1')}).ok);

  EXPECT_TRUE(Parse({"--serial", std::string(DEMO_SERIAL_MAX_LEN, '1')}).ok);
}

TEST(DemoOptionsTest, RejectsAnOptionGivenTwice) {
  EXPECT_FALSE(Parse({"--role", "auto", "--role", "server"}).ok);
  EXPECT_FALSE(Parse({"--serial", "1", "--serial", "2"}).ok);
}

TEST(DemoOptionsTest, RejectsAnOptionWithoutValue) {
  EXPECT_FALSE(Parse({"--role"}).ok);
  EXPECT_FALSE(Parse({"--serial", "1", "--role"}).ok);
}

TEST(DemoOptionsTest, RejectsWhatIsNotAnOption) {
  // The old positional role and the removed --remote option
  EXPECT_FALSE(Parse({"auto"}).ok);
  EXPECT_FALSE(Parse({"--remote", "0123abcd"}).ok);
  EXPECT_FALSE(Parse({"--role", "auto", "extra", "value"}).ok);
}

TEST(DemoOptionsTest, FailsWithoutArguments) {
  DemoOptions options;

  EXPECT_FALSE(DemoOptionsParse(5, nullptr, 5, &options));
  EXPECT_FALSE(DemoOptionsParse(5, nullptr, 5, nullptr));
}
