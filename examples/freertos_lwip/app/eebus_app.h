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
 * @brief A small EEBUS heat pump for FreeRTOS and lwIP: the LPC and MPC use cases and nothing else
 *
 * It shows the sequence that a firmware goes through, from the TLS random number generator to the stop of the service.
 * The listeners and the approver of the use cases are in this folder, with a comment where your own logic goes.
 */

#ifndef EXAMPLES_FREERTOS_LWIP_APP_EEBUS_APP_H_
#define EXAMPLES_FREERTOS_LWIP_APP_EEBUS_APP_H_

#include <stdint.h>

#include "src/common/eebus_errors.h"
#include "src/ship/api/tls_certificate_interface.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

typedef struct EebusApp EebusApp;

/**
 * @brief Creates the heat pump and starts the EEBUS service: the TLS server, the mDNS responder and the browse for
 * peers. The lwIP stack has to be up, with a netif that has an address.
 * @param port TCP port of the SHIP server, also announced by mDNS
 * @param tls_certificate Certificate and private key of the device, e.g. from TlsCertificateParseX509KeyPair(). The
 *        service uses it until EebusAppClose(), it is up to the caller to delete it afterwards.
 * @return The heat pump, or NULL on failure
 */
EebusApp* EebusAppOpen(uint16_t port, TlsCertificateObject* tls_certificate);

/**
 * @brief Stops the EEBUS service and frees everything, including the connections to the peers
 * @param app Heat pump, NULL is ignored
 */
void EebusAppClose(EebusApp* app);

/**
 * @brief Trusts a peer. The service connects to it as soon as mDNS has found it.
 * @param app Heat pump
 * @param ski SKI of the peer: 40 hexadecimal digits, which a user reads from the peer or enters in a menu
 */
void EebusAppRegisterRemoteSki(EebusApp* app, const char* ski);

/**
 * @brief Forgets a trusted peer and closes its connection
 * @param app Heat pump
 * @param ski SKI of the peer
 */
void EebusAppUnregisterRemoteSki(EebusApp* app, const char* ski);

/**
 * @brief Publishes the total electrical power of the heat pump for the MPC use case
 * @param app Heat pump
 * @param power_total Power in W scaled by 10^(-2): 99000 is 990.00 W
 * @return kEebusErrorOk on success, otherwise the error code
 */
EebusError EebusAppSetPowerTotal(EebusApp* app, int32_t power_total);

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // EXAMPLES_FREERTOS_LWIP_APP_EEBUS_APP_H_
