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
 * @brief CS LPC Approver implementation declarations
 */

#ifndef EXAMPLES_FREERTOS_LWIP_APP_CS_LPC_APPROVER_H_
#define EXAMPLES_FREERTOS_LWIP_APP_CS_LPC_APPROVER_H_

#include <stddef.h>

#include "src/common/eebus_malloc.h"
#include "src/use_case/actor/cs/cs_lp.h"
#include "src/use_case/api/cs_lpc_approver_interface.h"

#ifdef __cplusplus
extern "C" {
#endif  // __cplusplus

/**
 * @brief Creates the approver of the power limits that a peer wants to write
 * @param cs_lpc LPC use case that the approver answers for, it has to outlive the approver
 * @return The approver, or NULL if the memory allocation failed. Release it with CsLpcApproverDelete().
 */
CsLpcApproverObject* CsLpcApproverCreate(CsLpUseCaseObject* cs_lpc);

/**
 * @brief Destructs and frees an approver created by CsLpcApproverCreate()
 * @param cs_lpc_approver Approver to delete, may be NULL
 */
static inline void CsLpcApproverDelete(CsLpcApproverObject* cs_lpc_approver) {
  if (cs_lpc_approver != NULL) {
    CS_LPC_APPROVER_DESTRUCT(cs_lpc_approver);
    EEBUS_FREE(cs_lpc_approver);
  }
}

#ifdef __cplusplus
}
#endif  // __cplusplus

#endif  // EXAMPLES_FREERTOS_LWIP_APP_CS_LPC_APPROVER_H_
