/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <esp_aliro.h>

esp_err_t access_document_init(void);
bool access_document_requires_refresh(const esp_aliro_expedited_result_t *authentication);

/* The caller authorizes the authenticated credential first. All SDK views are consumed before returning.
 * The return value preserves the local result. If non-NULL, out_rejection_status is written only when a document
 * rejection can be reported in the step-up phase. Success, local faults and ENVELOPE errors leave it unchanged.
 */
esp_err_t access_document_authorize(esp_aliro_session_handle_t session, esp_aliro_message_exchange_cb_t exchange,
                                    const esp_aliro_expedited_result_t *authentication,
                                    esp_aliro_reader_status_t *out_rejection_status);
