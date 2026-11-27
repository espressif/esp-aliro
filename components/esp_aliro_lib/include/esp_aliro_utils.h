/*
 * SPDX-FileCopyrightText: 2026 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <esp_aliro_types.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Visit an extension after the complete element has passed validation.
 *
 * Defer authorization/actions until parsing succeeds; discard collected policy on failure.
 * Visitor effects are not rolled back.
 *
 * @param[in] extension Callback-local envelope; payload bytes borrow the element buffer.
 * @param[inout] context Application state passed to the parser, or NULL.
 *
 * @return
 *      - ESP_OK to continue
 *      - ESP_ERR_NOT_SUPPORTED for an unhandled critical access extension
 *      - Other errors to abort parsing; propagated unchanged to the caller
 */
typedef esp_err_t (*esp_aliro_access_extension_visitor_t)(const esp_aliro_access_extension_t *extension, void *context);

/**
 * @brief Structurally parse a plaintext mdoc DeviceResponse.
 *
 * Validates CBOR, COSE and Access Document structure, not authentication or authorization.
 * Empty or absent documents are accepted; otherwise exactly one Access Document is required.
 * Only Revocation Documents may accompany it; they are skipped without verification or interpretation.
 * Keep the input alive and unchanged while consuming borrowed output views.
 *
 * @param[in] device_response Plaintext DeviceResponse buffer.
 * @param[in] device_response_size Buffer length in bytes.
 * @param[out] out_document Borrowed document and metadata; cleared on failure.
 *
 * @return
 *      - ESP_OK on structural validation, including a response without an Access Document
 *      - ESP_ERR_INVALID_ARG if any argument is invalid
 *      - ESP_ERR_INVALID_RESPONSE for malformed or unsupported document structure
 */
esp_err_t esp_aliro_utils_access_document_parse(const uint8_t *device_response, size_t device_response_size,
                                                esp_aliro_access_document_t *out_document);

/**
 * @brief Encode a canonical one-element Aliro Access Document DeviceRequest.
 *
 * @param[in] element_identifier Access-system-defined UTF-8 element identifier.
 * @param[in] element_identifier_size Identifier length in bytes, from 1 to 128.
 * @param[in] intent_to_store Whether the User Device may store the request.
 * @param[out] out_request Output buffer, or NULL to query the required size.
 * @param[inout] out_request_size Input: capacity. Output: encoded or required size on ESP_OK or ESP_ERR_INVALID_SIZE.
 *
 * @return
 *      - ESP_OK when the request is written
 *      - ESP_ERR_INVALID_ARG for invalid arguments or an invalid UTF-8 identifier
 *      - ESP_ERR_INVALID_SIZE for a size query or insufficient capacity; reports the required size
 */
esp_err_t esp_aliro_utils_access_document_request_encode(const uint8_t *element_identifier,
                                                         size_t element_identifier_size, bool intent_to_store,
                                                         uint8_t *out_request, size_t *out_request_size);

/**
 * @brief Authenticate an Access Document and one requested element.
 *
 * Verifies all disclosed item digests, the IssuerAuth ES256 signature/issuer identity, session credential
 * binding, validity time and AccessIteration. Element interpretation and authorization remain with
 * the caller. Keep the document buffer alive and unchanged while using borrowed output views.
 *
 * Without x5chain, the trusted issuer key authenticates IssuerAuth and kid must identify it.
 * With x5chain, the trusted CA key authenticates the leaf; its key signs IssuerAuth and must match
 * any kid. Certificate chains and revocation are unsupported. Missing trusted time is rejected
 * when the document requires time verification.
 *
 * After success, advance the per-issuer AccessIteration only for a present, larger document
 * iteration. Never decrease it for absent/older values; cached documents retain their own iteration.
 *
 * @param[in] document Parsed Access Document with its original buffer unchanged.
 * @param[in] element_identifier Requested element identifier.
 * @param[in] element_identifier_size Identifier length in bytes, from 1 to 128.
 * @param[in] params Trusted issuer, session credential, time and freshness inputs.
 * @param[out] out_verified Borrowed element and authenticated metadata; cleared on failure.
 *
 * @return
 *      - ESP_OK when the document and requested element are authenticated
 *      - ESP_ERR_INVALID_ARG for invalid arguments or trusted-key inputs
 *      - ESP_ERR_INVALID_RESPONSE if structure, authentication, binding, time or freshness checks fail
 *      - ESP_ERR_NO_MEM if signature-verification storage cannot be allocated
 */
esp_err_t esp_aliro_utils_access_document_verify(const esp_aliro_access_document_t *document,
                                                 const uint8_t *element_identifier, size_t element_identifier_size,
                                                 const esp_aliro_document_verification_params_t *params,
                                                 esp_aliro_verified_access_document_t *out_verified);

/**
 * @brief Decode verified AccessData without evaluating authorization.
 *
 * Requires Version 1; other fields are optional. Each AccessRule carries Capabilities with at least
 * one nonzero bit; a rule whose AllowScheduleIds or DenyScheduleIds cannot be evaluated is dropped
 * rather than invalidating the element, and ESP_ERR_NOT_SUPPORTED reports that no rule survived
 * (7.3.3). ReaderRules stay uninterpreted, and Schedules is accepted as a bounded array of maps
 * without being interpreted.
 * Access extensions require four items with explicit criticality. Validates complete deterministic CBOR,
 * unique keys, bounds and envelopes before callbacks. No allocation or extension-count limit is imposed.
 * Caller retains required document/time verification, ReaderRule lookup and authorization.
 *
 * @param[in] verified Verified element; keep its buffer alive and unchanged while consuming ID/payload views.
 * @param[in] visitor Optional visitor; NULL ignores non-access/non-critical extensions and rejects critical ones.
 * @param[inout] context Visitor state, or NULL; passed through unchanged.
 * @param[out] out_data Typed fields with a borrowed ID; cleared on failure.
 *
 * @return
 *      - ESP_OK on decoding, not an access grant
 *      - ESP_ERR_INVALID_ARG if any argument is invalid
 *      - ESP_ERR_INVALID_RESPONSE for malformed or schema-invalid input
 *      - ESP_ERR_NOT_SUPPORTED for unsupported versions, fields or encodings, when every AccessRule
 *        is inapplicable, or for critical extensions without a visitor
 *      - Any error returned by the visitor, propagated unchanged
 */
esp_err_t esp_aliro_utils_access_data_parse(const esp_aliro_verified_access_document_t *verified,
                                            esp_aliro_access_extension_visitor_t visitor, void *context,
                                            esp_aliro_access_data_t *out_data);

/**
 * @brief Derive the Aliro key slot from a credential public key.
 *
 * @param[in] cred_pubkey_pem Credential public key in X.509 PEM format.
 * @param[in] cred_pubkey_len Input length in bytes.
 * @param[out] key_slot Output key-slot buffer.
 * @param[inout] key_slot_len Input: capacity. Output: 8 bytes on success; unchanged on failure.
 *
 * @return
 *      - ESP_OK when the key slot is written
 *      - ESP_ERR_INVALID_ARG if any argument is invalid
 *      - ESP_ERR_ALIRO_NO_BUFFER if key_slot is too small
 *      - ESP_FAIL if key parsing or processing fails
 */
esp_err_t esp_aliro_utils_get_key_slot_from_cred_pubkey(const char *cred_pubkey_pem, size_t cred_pubkey_len,
                                                        uint8_t *key_slot, size_t *key_slot_len);

/**
 * @brief Convert a P-256 public key to PEM.
 *
 * @param[in] raw_data Public key as uncompressed SEC1 bytes or DER.
 * @param[in] raw_data_len Input length in bytes.
 * @param[out] pub_key_pem Output PEM bytes; no NUL terminator is written.
 * @param[inout] pub_key_pem_len Input: capacity. Output: bytes written on success; unchanged on failure.
 *
 * @return
 *      - ESP_OK when PEM bytes are written
 *      - ESP_ERR_INVALID_ARG if any argument is invalid
 *      - ESP_ERR_INVALID_SIZE if pub_key_pem is too small
 *      - ESP_FAIL if key parsing or serialization fails
 */
esp_err_t esp_aliro_utils_get_pubkey_pem_from_raw_data(const uint8_t *raw_data, size_t raw_data_len, char *pub_key_pem,
                                                       size_t *pub_key_pem_len);

/**
 * @brief Convert a P-256 private key to PEM.
 *
 * @param[in] raw_data Private key as a 32-byte scalar or DER.
 * @param[in] raw_data_len Input length in bytes.
 * @param[out] priv_key_pem Output PEM bytes; no NUL terminator is written.
 * @param[inout] priv_key_pem_len Input: capacity. Output: bytes written on success; unchanged on failure.
 *
 * @return
 *      - ESP_OK when PEM bytes are written
 *      - ESP_ERR_INVALID_ARG if any argument is invalid
 *      - ESP_ERR_INVALID_SIZE if priv_key_pem is too small
 *      - ESP_FAIL if key parsing or serialization fails
 */
esp_err_t esp_aliro_utils_get_privkey_pem_from_raw_data(const uint8_t *raw_data, size_t raw_data_len,
                                                        char *priv_key_pem, size_t *priv_key_pem_len);

#ifdef __cplusplus
}
#endif
