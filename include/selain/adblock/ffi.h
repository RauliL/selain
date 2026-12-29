/*
 * Copyright (c) 2026, Rauli Laine
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice,
 *    this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct SelainAdblockEngine SelainAdblockEngine;

typedef struct SelainAdblockList
{
  const char* text;
  int format; /* 0 = standard ABP/EasyList, 1 = hosts */
} SelainAdblockList;

SelainAdblockEngine* selain_adblock_engine_create_from_lists(
  const SelainAdblockList* lists,
  size_t count
);

SelainAdblockEngine* selain_adblock_engine_deserialize(
  const uint8_t* data,
  size_t len
);

int selain_adblock_engine_serialize(
  const SelainAdblockEngine* engine,
  uint8_t** out_data,
  size_t* out_len
);

int selain_adblock_engine_should_block(
  const SelainAdblockEngine* engine,
  const char* url,
  const char* source_url,
  const char* request_type,
  const char* method
);

char* selain_adblock_engine_cosmetic_resources(
  const SelainAdblockEngine* engine,
  const char* url
);

char* selain_adblock_engine_hidden_class_id_selectors(
  const SelainAdblockEngine* engine,
  const char* const* classes,
  size_t classes_len,
  const char* const* ids,
  size_t ids_len,
  const char* const* exceptions,
  size_t exceptions_len
);

void selain_adblock_engine_destroy(SelainAdblockEngine* engine);
void selain_adblock_string_free(char* text);
void selain_adblock_bytes_free(uint8_t* data, size_t len);

#ifdef __cplusplus
}
#endif
