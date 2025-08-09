/*
OBS Image Display Plugin - Image Loader Implementation
Copyright (C) 2024 Developer

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "image-loader.h"
#include <plugin-support.h>
#include <obs-module.h>
#include <graphics/graphics.h>
#include <util/threading.h>
#include <util/platform.h>
#include <curl/curl.h>
#include <nlohmann/json.hpp>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <pthread.h>

using json = nlohmann::json;

// Global CURL handle for reuse
static CURL *global_curl = NULL;
static pthread_mutex_t curl_mutex;
static bool loader_initialized = false;

// Supported image formats
static const char *supported_formats[] = {
	".jpg", ".jpeg", ".png", ".bmp", ".gif", ".tga", ".webp", NULL
};

bool image_loader_init(void)
{
	if (loader_initialized) {
		return true;
	}
	
	// Initialize CURL
	if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK) {
		obs_log(LOG_ERROR, "Failed to initialize CURL");
		return false;
	}
	
	global_curl = curl_easy_init();
	if (!global_curl) {
		obs_log(LOG_ERROR, "Failed to create CURL handle");
		curl_global_cleanup();
		return false;
	}
	
	if (pthread_mutex_init(&curl_mutex, NULL) != 0) {
		obs_log(LOG_ERROR, "Failed to initialize CURL mutex");
		curl_easy_cleanup(global_curl);
		curl_global_cleanup();
		return false;
	}
	
	loader_initialized = true;
	obs_log(LOG_INFO, "Image loader initialized successfully");
	return true;
}

void image_loader_cleanup(void)
{
	if (!loader_initialized) {
		return;
	}
	
	pthread_mutex_destroy(&curl_mutex);
	
	if (global_curl) {
		curl_easy_cleanup(global_curl);
		global_curl = NULL;
	}
	
	curl_global_cleanup();
	loader_initialized = false;
	obs_log(LOG_INFO, "Image loader cleaned up");
}

size_t write_callback(void *contents, size_t size, size_t nmemb, http_response_t *response)
{
	size_t realsize = size * nmemb;
	char *ptr = realloc(response->data, response->size + realsize + 1);
	
	if (!ptr) {
		obs_log(LOG_ERROR, "Memory allocation failed in write_callback");
		return 0;
	}
	
	response->data = ptr;
	memcpy(&(response->data[response->size]), contents, realsize);
	response->size += realsize;
	response->data[response->size] = 0;
	
	return realsize;
}

size_t header_callback(char *buffer, size_t size, size_t nitems, http_response_t *response)
{
	size_t realsize = size * nitems;
	
	// Check for Content-Type header
	if (strncasecmp(buffer, "Content-Type:", 13) == 0) {
		char *type_start = buffer + 13;
		while (*type_start == ' ') type_start++; // Skip spaces
		
		char *type_end = strchr(type_start, '\r');
		if (!type_end) type_end = strchr(type_start, '\n');
		if (!type_end) type_end = type_start + strlen(type_start);
		
		size_t type_len = type_end - type_start;
		if (response->content_type) {
			free(response->content_type);
		}
		response->content_type = malloc(type_len + 1);
		if (response->content_type) {
			strncpy(response->content_type, type_start, type_len);
			response->content_type[type_len] = '\0';
		}
	}
	
	return realsize;
}

http_response_t *http_get(const char *url, const char **headers, int header_count, int timeout)
{
	if (!loader_initialized || !global_curl) {
		obs_log(LOG_ERROR, "Image loader not initialized");
		return NULL;
	}
	
	http_response_t *response = calloc(1, sizeof(http_response_t));
	if (!response) {
		obs_log(LOG_ERROR, "Failed to allocate response structure");
		return NULL;
	}
	
	pthread_mutex_lock(&curl_mutex);
	
	// Reset CURL handle
	curl_easy_reset(global_curl);
	
	// Set basic options
	curl_easy_setopt(global_curl, CURLOPT_URL, url);
	curl_easy_setopt(global_curl, CURLOPT_WRITEFUNCTION, write_callback);
	curl_easy_setopt(global_curl, CURLOPT_WRITEDATA, response);
	curl_easy_setopt(global_curl, CURLOPT_HEADERFUNCTION, header_callback);
	curl_easy_setopt(global_curl, CURLOPT_HEADERDATA, response);
	curl_easy_setopt(global_curl, CURLOPT_FOLLOWLOCATION, 1L);
	curl_easy_setopt(global_curl, CURLOPT_TIMEOUT, timeout > 0 ? timeout : 30);
	curl_easy_setopt(global_curl, CURLOPT_USERAGENT, "OBS-Image-Display-Plugin/1.0");
	curl_easy_setopt(global_curl, CURLOPT_SSL_VERIFYPEER, 1L);
	curl_easy_setopt(global_curl, CURLOPT_SSL_VERIFYHOST, 2L);
	
	// Set custom headers if provided
	struct curl_slist *header_list = NULL;
	if (headers && header_count > 0) {
		for (int i = 0; i < header_count; i++) {
			header_list = curl_slist_append(header_list, headers[i]);
		}
		curl_easy_setopt(global_curl, CURLOPT_HTTPHEADER, header_list);
	}
	
	// Perform the request
	CURLcode res = curl_easy_perform(global_curl);
	
	// Get response code
	curl_easy_getinfo(global_curl, CURLINFO_RESPONSE_CODE, &response->response_code);
	
	// Cleanup headers
	if (header_list) {
		curl_slist_free_all(header_list);
	}
	
	pthread_mutex_unlock(&curl_mutex);
	
	if (res != CURLE_OK) {
		obs_log(LOG_ERROR, "CURL request failed: %s", curl_easy_strerror(res));
		http_response_free(response);
		return NULL;
	}
	
	if (response->response_code != 200) {
		obs_log(LOG_WARNING, "HTTP request returned code %ld for URL: %s", 
			response->response_code, url);
	}
	
	return response;
}

void http_response_free(http_response_t *response)
{
	if (!response) return;
	
	if (response->data) {
		free(response->data);
	}
	if (response->content_type) {
		free(response->content_type);
	}
	free(response);
}

char *extract_json_string(const char *json_data, const char *path)
{
	if (!json_data || !path) {
		return NULL;
	}
	
	try {
		json root = json::parse(json_data);
		
		// Split path by dots and traverse JSON
		json current = root;
		char *path_copy = strdup(path);
		char *token = strtok(path_copy, ".");
		
		while (token && !current.is_null()) {
			if (current.contains(token)) {
				current = current[token];
			} else {
				current = json();
				break;
			}
			token = strtok(NULL, ".");
		}
		
		char *result = NULL;
		if (current.is_string()) {
			std::string str_value = current.get<std::string>();
			result = strdup(str_value.c_str());
		}
		
		free(path_copy);
		return result;
	} catch (const json::exception& e) {
		obs_log(LOG_ERROR, "Failed to parse JSON data: %s", e.what());
		return NULL;
	}
}

bool validate_json_path(const char *json_data, const char *path)
{
	char *value = extract_json_string(json_data, path);
	bool valid = (value != NULL);
	if (value) {
		free(value);
	}
	return valid;
}

image_load_result_t *process_image_data(const uint8_t *data, size_t size)
{
	image_load_result_t *result = calloc(1, sizeof(image_load_result_t));
	if (!result) {
		return NULL;
	}
	
	// For now, we'll use a simple approach and assume the data is valid
	// In a real implementation, you would use a library like stb_image or FreeImage
	// to decode various image formats
	
	// This is a placeholder implementation
	// You should replace this with actual image decoding logic
	result->data = malloc(size);
	if (!result->data) {
		free(result);
		return NULL;
	}
	
	memcpy(result->data, data, size);
	result->size = size;
	result->width = 0;  // Would be set by image decoder
	result->height = 0; // Would be set by image decoder
	result->format = GS_RGBA; // Would be determined by image decoder
	result->success = true;
	
	obs_log(LOG_INFO, "Image data processed (placeholder implementation)");
	return result;
}

void image_load_result_free(image_load_result_t *result)
{
	if (!result) return;
	
	if (result->data) {
		free(result->data);
	}
	if (result->error_message) {
		free(result->error_message);
	}
	free(result);
}

gs_texture_t *create_texture_from_image_data(const uint8_t *data, uint32_t width, uint32_t height, uint32_t format)
{
	if (!data || width == 0 || height == 0) {
		return NULL;
	}
	
	gs_texture_t *texture = gs_texture_create(width, height, format, 1, &data, 0);
	if (!texture) {
		obs_log(LOG_ERROR, "Failed to create texture from image data");
	}
	
	return texture;
}

const char *get_file_extension(const char *filename)
{
	if (!filename) return NULL;
	
	const char *dot = strrchr(filename, '.');
	return dot ? dot : "";
}

bool is_supported_image_format(const char *filename)
{
	const char *ext = get_file_extension(filename);
	if (!ext) return false;
	
	for (int i = 0; supported_formats[i]; i++) {
		if (strcasecmp(ext, supported_formats[i]) == 0) {
			return true;
		}
	}
	return false;
}

const char *get_curl_error_string(CURLcode code)
{
	return curl_easy_strerror(code);
}

const char *get_image_error_string(int error_code)
{
	// Define error codes and messages
	switch (error_code) {
	case 0: return "No error";
	case 1: return "Invalid image format";
	case 2: return "Memory allocation failed";
	case 3: return "File not found";
	case 4: return "Network error";
	default: return "Unknown error";
	}
}

// Async loading functions (simplified implementations)
bool load_image_from_url(const char *url, image_load_callback_t callback, void *user_data)
{
	if (!url || !callback) {
		return false;
	}
	
	// In a real implementation, this would be done in a separate thread
	http_response_t *response = http_get(url, NULL, 0, 30);
	if (!response) {
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Failed to download image");
		callback(&result, user_data);
		image_load_result_free(&result);
		return false;
	}
	
	if (response->response_code == 200 && response->data && response->size > 0) {
		image_load_result_t *result = process_image_data((uint8_t*)response->data, response->size);
		if (result) {
			callback(result, user_data);
			image_load_result_free(result);
		}
	} else {
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Invalid response from server");
		callback(&result, user_data);
		image_load_result_free(&result);
	}
	
	http_response_free(response);
	return true;
}

bool load_image_from_api(const api_config_t *config, image_load_callback_t callback, void *user_data)
{
	if (!config || !config->endpoint || !config->json_path || !callback) {
		return false;
	}
	
	// Get JSON data from API
	const char **headers = NULL;
	if (config->header_count > 0) {
		headers = (const char**)config->headers;
	}
	
	http_response_t *response = http_get(config->endpoint, headers, config->header_count, config->timeout);
	if (!response || response->response_code != 200) {
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Failed to get API response");
		callback(&result, user_data);
		image_load_result_free(&result);
		if (response) http_response_free(response);
		return false;
	}
	
	// Extract image URL from JSON
	char *image_url = extract_json_string(response->data, config->json_path);
	http_response_free(response);
	
	if (!image_url) {
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Failed to extract image URL from JSON");
		callback(&result, user_data);
		image_load_result_free(&result);
		return false;
	}
	
	// Load image from extracted URL
	bool success = load_image_from_url(image_url, callback, user_data);
	free(image_url);
	return success;
}

bool load_image_from_file(const char *file_path, image_load_callback_t callback, void *user_data)
{
	if (!file_path || !callback) {
		return false;
	}
	
	if (!is_supported_image_format(file_path)) {
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Unsupported image format");
		callback(&result, user_data);
		image_load_result_free(&result);
		return false;
	}
	
	// Read file
	FILE *file = fopen(file_path, "rb");
	if (!file) {
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Failed to open file");
		callback(&result, user_data);
		image_load_result_free(&result);
		return false;
	}
	
	// Get file size
	fseek(file, 0, SEEK_END);
	long file_size = ftell(file);
	fseek(file, 0, SEEK_SET);
	
	if (file_size <= 0) {
		fclose(file);
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Invalid file size");
		callback(&result, user_data);
		image_load_result_free(&result);
		return false;
	}
	
	// Read file data
	uint8_t *data = malloc(file_size);
	if (!data) {
		fclose(file);
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Memory allocation failed");
		callback(&result, user_data);
		image_load_result_free(&result);
		return false;
	}
	
	size_t read_size = fread(data, 1, file_size, file);
	fclose(file);
	
	if (read_size != (size_t)file_size) {
		free(data);
		image_load_result_t result = {0};
		result.success = false;
		result.error_message = strdup("Failed to read file completely");
		callback(&result, user_data);
		image_load_result_free(&result);
		return false;
	}
	
	// Process image data
	image_load_result_t *result = process_image_data(data, file_size);
	free(data);
	
	if (result) {
		callback(result, user_data);
		image_load_result_free(result);
		return true;
	}
	
	image_load_result_t error_result = {0};
	error_result.success = false;
	error_result.error_message = strdup("Failed to process image data");
	callback(&error_result, user_data);
	image_load_result_free(&error_result);
	return false;
}