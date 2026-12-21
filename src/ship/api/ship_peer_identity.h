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

#ifndef SRC_SHIP_API_SHIP_PEER_IDENTITY_H_
#define SRC_SHIP_API_SHIP_PEER_IDENTITY_H_

typedef struct ShipPeerIdentity {
  /** @brief Certificate SKI when available. */
  const char* ski;

  /** @brief SHIP ID of the peer. */
  const char* ship_id;

  /** @brief Verified SHIP Pairing SHA-256 fingerprint, or NULL for classic trust. */
  const char* pairing_fingerprint;
} ShipPeerIdentity;

#endif  // SRC_SHIP_API_SHIP_PEER_IDENTITY_H_
