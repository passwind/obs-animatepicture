/*
OBS Image Display Plugin - Image Loader Header
Copyright (C) 2024 Developer

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/threading.h>

#include <curl/curl.h>
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// HTTP response structure
typedef struct {
	char *data;
	size_t size;
	long response_code;
	char *content_type;
} http_response_t;

// Image load result
typedef struct {
	uint8_t *data;
	size_t size;
	uint32_t width;
	uint32_t height;
	uint32_t format; // GS_RGBA, GS_BGRA, etc.
	bool success;
	char *error_message;
} image_load_result_t;

// Image load callback function type
typedef void (*image_load_callback_t)(image_load_result_t *result, void *user_data);

// API configuration
typedef struct {
	char *endpoint;
	char *json_path;
	char *headers[16]; // Max 16 custom headers
	int header_count;
	int timeout; // seconds
} api_config_t;

// Image loader functions
bool image_loader_init(void);
void image_loader_cleanup(void);

// URL-based image loading
bool load_image_from_url(const char *url, image_load_callback_t callback, void *user_data);

// API-based image loading
bool load_image_from_api(const api_config_t *config, image_load_callback_t callback, void *user_data);

// Local file image loading
bool load_image_from_file(const char *file_path, image_load_callback_t callback, void *user_data);

// HTTP utility functions
http_response_t *http_get(const char *url, const char **headers, int header_count, int timeout);
void http_response_free(http_response_t *response);

// JSON utility functions
char *extract_json_string(const char *json_data, const char *path);
bool validate_json_path(const char *json_data, const char *path);

// Image processing functions
image_load_result_t *process_image_data(const uint8_t *data, size_t size);
void image_load_result_free(image_load_result_t *result);
gs_texture_t *create_texture_from_image_data(const uint8_t *data, uint32_t width, uint32_t height, uint32_t format);

// Utility functions
size_t write_callback(void *contents, size_t size, size_t nmemb, http_response_t *response);
size_t header_callback(char *buffer, size_t size, size_t nitems, http_response_t *response);
const char *get_file_extension(const char *filename);
bool is_supported_image_format(const char *filename);

// Error handling
const char *get_curl_error_string(CURLcode code);
const char *get_image_error_string(int error_code);

#ifdef __cplusplus
}
#endif