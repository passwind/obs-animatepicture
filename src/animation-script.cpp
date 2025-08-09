/*
OBS Image Display Plugin - Animation Script Implementation
Copyright (C) 2024 Developer

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "animation-script.h"
#include "image-loader.h"
#include <plugin-support.h>
#include <obs-module.h>
#include <util/threading.h>
#include <util/platform.h>
#include <nlohmann/json.hpp>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>

using json = nlohmann::json;

// Global script system state
static bool script_system_initialized = false;
static pthread_mutex_t script_mutex;

bool animation_script_init(void)
{
	if (script_system_initialized) {
		return true;
	}
	
	if (pthread_mutex_init(&script_mutex, NULL) != 0) {
		obs_log(LOG_ERROR, "Failed to initialize script system mutex");
		return false;
	}
	
	script_system_initialized = true;
	obs_log(LOG_INFO, "Animation script system initialized successfully");
	return true;
}

void animation_script_cleanup(void)
{
	if (!script_system_initialized) {
		return;
	}
	
	pthread_mutex_destroy(&script_mutex);
	script_system_initialized = false;
	obs_log(LOG_INFO, "Animation script system cleaned up");
}

animation_script_t *load_script_from_file(const char *file_path)
{
	if (!file_path) {
		obs_log(LOG_ERROR, "Invalid file path for script loading");
		return NULL;
	}
	
	FILE *file = fopen(file_path, "r");
	if (!file) {
		obs_log(LOG_ERROR, "Failed to open script file: %s", file_path);
		return NULL;
	}
	
	// Get file size
	fseek(file, 0, SEEK_END);
	long file_size = ftell(file);
	fseek(file, 0, SEEK_SET);
	
	if (file_size <= 0) {
		fclose(file);
		obs_log(LOG_ERROR, "Invalid script file size: %s", file_path);
		return NULL;
	}
	
	// Read file content
	char *json_string = malloc(file_size + 1);
	if (!json_string) {
		fclose(file);
		obs_log(LOG_ERROR, "Memory allocation failed for script file");
		return NULL;
	}
	
	size_t read_size = fread(json_string, 1, file_size, file);
	fclose(file);
	
	if (read_size != (size_t)file_size) {
		free(json_string);
		obs_log(LOG_ERROR, "Failed to read script file completely: %s", file_path);
		return NULL;
	}
	
	json_string[file_size] = '\0';
	
	// Parse JSON
	animation_script_t *script = load_script_from_json(json_string);
	free(json_string);
	
	if (script) {
		strncpy(script->local_path, file_path, sizeof(script->local_path) - 1);
		script->local_path[sizeof(script->local_path) - 1] = '\0';
	}
	
	return script;
}

animation_script_t *load_script_from_json(const char *json_string)
{
	if (!json_string) {
		obs_log(LOG_ERROR, "Invalid JSON string for script parsing");
		return NULL;
	}
	
	try {
		json root = json::parse(json_string);
		
		// Validate JSON structure
		char *error_message = NULL;
		if (!validate_script_json(root, &error_message)) {
			obs_log(LOG_ERROR, "Script validation failed: %s", error_message ? error_message : "Unknown error");
			if (error_message) free(error_message);
			return NULL;
		}
		
		// Parse script
		if (!root.contains("script")) {
			obs_log(LOG_ERROR, "Missing 'script' object in JSON");
			return NULL;
		}
		
		animation_script_t *script = parse_script_json(root["script"]);
		if (script) {
			// Store raw JSON as string
			std::string json_str = root.dump();
			script->raw_json_str = strdup(json_str.c_str());
		}
		
		return script;
	} catch (const json::exception& e) {
		obs_log(LOG_ERROR, "Failed to parse script JSON: %s", e.what());
		return NULL;
	}
}

animation_script_t *parse_script_json(const void *json_ptr)
{
	if (!json_ptr) return NULL;
	
	const json& json_obj = *static_cast<const json*>(json_ptr);
	
	animation_script_t *script = calloc(1, sizeof(animation_script_t));
	if (!script) {
		obs_log(LOG_ERROR, "Memory allocation failed for animation script");
		return NULL;
	}
	
	// Parse basic properties
	if (json_obj.contains("id") && json_obj["id"].is_string()) {
		std::string id_str = json_obj["id"].get<std::string>();
		strncpy(script->id, id_str.c_str(), sizeof(script->id) - 1);
	}
	
	if (json_obj.contains("name") && json_obj["name"].is_string()) {
		std::string name_str = json_obj["name"].get<std::string>();
		strncpy(script->name, name_str.c_str(), sizeof(script->name) - 1);
	}
	
	if (json_obj.contains("version") && json_obj["version"].is_string()) {
		std::string version_str = json_obj["version"].get<std::string>();
		strncpy(script->version, version_str.c_str(), sizeof(script->version) - 1);
	}
	
	if (json_obj.contains("description") && json_obj["description"].is_string()) {
		std::string desc_str = json_obj["description"].get<std::string>();
		strncpy(script->description, desc_str.c_str(), sizeof(script->description) - 1);
	}
	
	if (json_obj.contains("duration") && json_obj["duration"].is_number()) {
		script->duration = json_obj["duration"].get<float>();
	}
	
	if (json_obj.contains("fps") && json_obj["fps"].is_number()) {
		script->fps = json_obj["fps"].get<int>();
	} else {
		script->fps = 60; // Default FPS
	}
	
	// Parse timelines
	if (json_obj.contains("timelines") && json_obj["timelines"].is_array()) {
		const auto& timelines = json_obj["timelines"];
		script->timeline_count = timelines.size();
		if (script->timeline_count > 0) {
			script->timelines = (script_timeline_t*)calloc(script->timeline_count, sizeof(script_timeline_t));
			if (!script->timelines) {
				obs_log(LOG_ERROR, "Memory allocation failed for timelines");
				animation_script_free(script);
				return NULL;
			}
			
			for (int i = 0; i < script->timeline_count; i++) {
				script_timeline_t *timeline = parse_timeline_json(&timelines[i]);
				if (timeline) {
					memcpy(&script->timelines[i], timeline, sizeof(script_timeline_t));
					free(timeline);
				}
			}
		}
	}
	
	// Parse variables
	if (json.contains("variables") && json["variables"].is_object()) {
		auto variables = json["variables"];
		script->variable_count = variables.size();
		if (script->variable_count > 0) {
			script->variables = (script_variable_t*)calloc(script->variable_count, sizeof(script_variable_t));
			if (!script->variables) {
				obs_log(LOG_ERROR, "Memory allocation failed for variables");
				animation_script_free(script);
				return NULL;
			}
			
			int var_index = 0;
			for (auto& [key, value] : variables.items()) {
				if (var_index >= script->variable_count) break;
				
				strncpy(script->variables[var_index].name, key.c_str(), 
					sizeof(script->variables[var_index].name) - 1);
				
				if (value.is_string()) {
					strncpy(script->variables[var_index].value, value.get<std::string>().c_str(),
						sizeof(script->variables[var_index].value) - 1);
					script->variables[var_index].is_numeric = false;
				} else if (value.is_number()) {
					script->variables[var_index].numeric_value = value.get<float>();
					snprintf(script->variables[var_index].value, 
						sizeof(script->variables[var_index].value), "%.2f", 
						script->variables[var_index].numeric_value);
					script->variables[var_index].is_numeric = true;
				}
				
				var_index++;
			}
		}
	}
	
	// Parse events
	if (json.contains("events") && json["events"].is_array()) {
		auto events = json["events"];
		script->event_count = events.size();
		if (script->event_count > 0) {
			script->events = (script_event_t*)calloc(script->event_count, sizeof(script_event_t));
			if (!script->events) {
				obs_log(LOG_ERROR, "Memory allocation failed for events");
				animation_script_free(script);
				return NULL;
			}
			
			for (int i = 0; i < script->event_count; i++) {
				script_event_t *event = parse_event_json(&events[i]);
				if (event) {
					memcpy(&script->events[i], event, sizeof(script_event_t));
					free(event);
				}
			}
		}
	}
	
	obs_log(LOG_INFO, "Successfully parsed animation script: %s (duration: %.2fs, timelines: %d)", 
		script->name, script->duration, script->timeline_count);
	
	return script;
}

script_timeline_t *parse_timeline_json(const void *json_ptr)
{
	if (!json_ptr) return NULL;
	
	const json& json_obj = *static_cast<const json*>(json_ptr);
	
	script_timeline_t *timeline = (script_timeline_t*)calloc(1, sizeof(script_timeline_t));
	if (!timeline) return NULL;
	
	// Parse timeline properties
	if (json_obj.contains("id") && json_obj["id"].is_string()) {
		strncpy(timeline->id, json_obj["id"].get<std::string>().c_str(), sizeof(timeline->id) - 1);
	}
	
	if (json_obj.contains("name") && json_obj["name"].is_string()) {
		strncpy(timeline->name, json_obj["name"].get<std::string>().c_str(), sizeof(timeline->name) - 1);
	}
	
	if (json_obj.contains("type") && json_obj["type"].is_string()) {
		timeline->type = string_to_timeline_type(json_obj["type"].get<std::string>().c_str());
	}
	
	if (json_obj.contains("target") && json_obj["target"].is_string()) {
		strncpy(timeline->target, json_obj["target"].get<std::string>().c_str(), sizeof(timeline->target) - 1);
	}
	
	if (json_obj.contains("layer") && json_obj["layer"].is_number()) {
		timeline->layer = json_obj["layer"].get<int>();
	}
	
	if (json_obj.contains("startTime") && json_obj["startTime"].is_number()) {
		timeline->start_time = json_obj["startTime"].get<float>();
	}
	
	if (json_obj.contains("duration") && json_obj["duration"].is_number()) {
		timeline->duration = json_obj["duration"].get<float>();
	}
	
	// Parse keyframes
	if (json_obj.contains("keyframes") && json_obj["keyframes"].is_array()) {
		auto keyframes = json_obj["keyframes"];
		timeline->keyframe_count = keyframes.size();
		if (timeline->keyframe_count > 0) {
			timeline->keyframes = (keyframe_t*)calloc(timeline->keyframe_count, sizeof(keyframe_t));
			if (!timeline->keyframes) {
				free(timeline);
				return NULL;
			}
			
			for (int i = 0; i < timeline->keyframe_count; i++) {
				keyframe_t *keyframe = parse_keyframe_json(&keyframes[i]);
				if (keyframe) {
					memcpy(&timeline->keyframes[i], keyframe, sizeof(keyframe_t));
					free(keyframe);
				}
			}
		}
	}
	
	return timeline;
}

keyframe_t *parse_keyframe_json(const void *json_ptr)
{
	if (!json_ptr) return NULL;
	
	const json& json_obj = *static_cast<const json*>(json_ptr);
	
	keyframe_t *keyframe = (keyframe_t*)calloc(1, sizeof(keyframe_t));
	if (!keyframe) return NULL;
	
	// Parse time
	if (json_obj.contains("time") && json_obj["time"].is_number()) {
		keyframe->time = json_obj["time"].get<float>();
	}
	
	// Parse value (can be number or array)
	if (json_obj.contains("value")) {
		auto value = json_obj["value"];
		if (value.is_number()) {
			// Single value
			keyframe->value.x = value.get<float>();
		} else if (value.is_array()) {
			// Array of values
			int size = value.size();
			if (size >= 1) keyframe->value.x = value[0].get<float>();
			if (size >= 2) keyframe->value.y = value[1].get<float>();
			if (size >= 3) keyframe->value.z = value[2].get<float>();
			if (size >= 4) keyframe->value.w = value[3].get<float>();
		}
	}
	
	// Parse easing
	if (json_obj.contains("easing") && json_obj["easing"].is_string()) {
		keyframe->easing = string_to_easing_type(json_obj["easing"].get<std::string>().c_str());
	}
	
	// Parse interpolation
	if (json_obj.contains("interpolation") && json_obj["interpolation"].is_string()) {
		keyframe->interpolation = string_to_interpolation_type(json_obj["interpolation"].get<std::string>().c_str());
	}
	
	return keyframe;
}

script_event_t *parse_event_json(const void *json_ptr)
{
	if (!json_ptr) return NULL;
	
	const json& json_obj = *static_cast<const json*>(json_ptr);
	
	script_event_t *event = (script_event_t*)calloc(1, sizeof(script_event_t));
	if (!event) return NULL;
	
	if (json_obj.contains("time") && json_obj["time"].is_number()) {
		event->time = json_obj["time"].get<float>();
	}
	
	if (json_obj.contains("type") && json_obj["type"].is_string()) {
		strncpy(event->type, json_obj["type"].get<std::string>().c_str(), sizeof(event->type) - 1);
	}
	
	if (json_obj.contains("name") && json_obj["name"].is_string()) {
		strncpy(event->name, json_obj["name"].get<std::string>().c_str(), sizeof(event->name) - 1);
	}
	
	if (json_obj.contains("data")) {
		std::string data_str = json_obj["data"].dump();
		event->data_json = (char*)malloc(data_str.length() + 1);
		if (event->data_json) {
			strcpy(event->data_json, data_str.c_str());
		}
	}
	
	return event;
}

void animation_script_free(animation_script_t *script)
{
	if (!script) return;
	
	// Free timelines
	if (script->timelines) {
		for (int i = 0; i < script->timeline_count; i++) {
			if (script->timelines[i].keyframes) {
				free(script->timelines[i].keyframes);
			}
		}
		free(script->timelines);
	}
	
	// Free variables
	if (script->variables) {
		free(script->variables);
	}
	
	// Free events
	if (script->events) {
		for (int i = 0; i < script->event_count; i++) {
			if (script->events[i].data_json) {
				free(script->events[i].data_json);
			}
		}
		free(script->events);
	}
	
	// Free raw JSON
	if (script->raw_json_str) {
		free(script->raw_json_str);
	}
	
	free(script);
}

script_context_t *script_context_create(animation_script_t *script)
{
	if (!script) return NULL;
	
	script_context_t *context = calloc(1, sizeof(script_context_t));
	if (!context) return NULL;
	
	context->script = script;
	context->current_time = 0.0f;
	context->playback_speed = 1.0f;
	context->is_playing = false;
	context->is_looping = false;
	context->is_paused = false;
	
	// Initialize current values
	vec2_set(&context->current_position, 0.0f, 0.0f);
	vec2_set(&context->current_scale, 1.0f, 1.0f);
	context->current_rotation = 0.0f;
	context->current_opacity = 1.0f;
	vec4_set(&context->current_color, 1.0f, 1.0f, 1.0f, 1.0f);
	
	return context;
}

void script_context_free(script_context_t *context)
{
	if (context) {
		free(context);
	}
}

bool script_context_play(script_context_t *context)
{
	if (!context) return false;
	
	context->is_playing = true;
	context->is_paused = false;
	return true;
}

void script_context_pause(script_context_t *context)
{
	if (!context) return;
	
	context->is_paused = true;
}

void script_context_stop(script_context_t *context)
{
	if (!context) return;
	
	context->is_playing = false;
	context->is_paused = false;
	context->current_time = 0.0f;
}

void script_context_seek(script_context_t *context, float time)
{
	if (!context) return;
	
	context->current_time = fmaxf(0.0f, fminf(time, context->script->duration));
}

void script_context_update(script_context_t *context, float delta_time)
{
	if (!context || !context->is_playing || context->is_paused) {
		return;
	}
	
	context->current_time += delta_time * context->playback_speed;
	
	// Handle looping
	if (context->current_time >= context->script->duration) {
		if (context->is_looping) {
			context->current_time = fmodf(context->current_time, context->script->duration);
		} else {
			context->current_time = context->script->duration;
			context->is_playing = false;
		}
	}
	
	// Update current values from timelines
	for (int i = 0; i < context->script->timeline_count; i++) {
		script_timeline_t *timeline = &context->script->timelines[i];
		
		// Check if timeline is active at current time
		if (context->current_time >= timeline->start_time && 
			context->current_time <= timeline->start_time + timeline->duration) {
			
			float local_time = context->current_time - timeline->start_time;
			
			switch (timeline->type) {
			case TIMELINE_POSITION:
				timeline_get_vec2_at_time(timeline, local_time, &context->current_position);
				break;
			case TIMELINE_SCALE:
				timeline_get_vec2_at_time(timeline, local_time, &context->current_scale);
				break;
			case TIMELINE_ROTATION:
				context->current_rotation = timeline_get_value_at_time(timeline, local_time, 0);
				break;
			case TIMELINE_OPACITY:
				context->current_opacity = timeline_get_value_at_time(timeline, local_time, 0);
				break;
			case TIMELINE_COLOR:
				timeline_get_vec4_at_time(timeline, local_time, &context->current_color);
				break;
			}
		}
	}
	
	// Process events
	for (int i = 0; i < context->script->event_count; i++) {
		script_event_t *event = &context->script->events[i];
		if (fabsf(event->time - context->current_time) < 0.016f) { // ~1 frame tolerance
			if (context->event_callback) {
				context->event_callback(event, context->user_data);
			}
		}
	}
}

float timeline_get_value_at_time(const script_timeline_t *timeline, float time, int component)
{
	if (!timeline || !timeline->keyframes || timeline->keyframe_count == 0) {
		return 0.0f;
	}
	
	// Clamp time to timeline duration
	time = fmaxf(0.0f, fminf(time, timeline->duration));
	
	// Find surrounding keyframes
	int prev_idx = -1, next_idx = -1;
	
	for (int i = 0; i < timeline->keyframe_count; i++) {
		if (timeline->keyframes[i].time <= time) {
			prev_idx = i;
		}
		if (timeline->keyframes[i].time >= time && next_idx == -1) {
			next_idx = i;
		}
	}
	
	// Handle edge cases
	if (prev_idx == -1) {
		// Before first keyframe
		return (&timeline->keyframes[0].value.x)[component];
	}
	if (next_idx == -1 || prev_idx == next_idx) {
		// After last keyframe or exactly on keyframe
		return (&timeline->keyframes[prev_idx].value.x)[component];
	}
	
	// Interpolate between keyframes
	return interpolate_keyframes(&timeline->keyframes[prev_idx], 
								 &timeline->keyframes[next_idx], 
								 time, component);
}

void timeline_get_vec2_at_time(const script_timeline_t *timeline, float time, struct vec2 *result)
{
	if (!result) return;
	
	result->x = timeline_get_value_at_time(timeline, time, 0);
	result->y = timeline_get_value_at_time(timeline, time, 1);
}

void timeline_get_vec4_at_time(const script_timeline_t *timeline, float time, struct vec4 *result)
{
	if (!result) return;
	
	result->x = timeline_get_value_at_time(timeline, time, 0);
	result->y = timeline_get_value_at_time(timeline, time, 1);
	result->z = timeline_get_value_at_time(timeline, time, 2);
	result->w = timeline_get_value_at_time(timeline, time, 3);
}

float interpolate_keyframes(const keyframe_t *prev, const keyframe_t *next, float time, int component)
{
	if (!prev || !next) return 0.0f;
	
	float prev_value = (&prev->value.x)[component];
	float next_value = (&next->value.x)[component];
	
	if (prev->time == next->time) {
		return prev_value;
	}
	
	// Calculate normalized time between keyframes
	float t = (time - prev->time) / (next->time - prev->time);
	t = fmaxf(0.0f, fminf(1.0f, t));
	
	// Apply easing
	float eased_t = apply_easing(prev->easing, t);
	
	// Interpolate based on interpolation type
	switch (prev->interpolation) {
	case INTERP_LINEAR:
		return prev_value + (next_value - prev_value) * eased_t;
	case INTERP_STEP:
		return eased_t < 1.0f ? prev_value : next_value;
	case INTERP_BEZIER:
		// Simplified bezier (could be enhanced with control points)
		return prev_value + (next_value - prev_value) * eased_t;
	default:
		return prev_value + (next_value - prev_value) * eased_t;
	}
}

float apply_easing(script_easing_type_t easing, float t)
{
	switch (easing) {
	case SCRIPT_EASING_LINEAR:
		return t;
	case SCRIPT_EASING_EASE_IN:
		return t * t;
	case SCRIPT_EASING_EASE_OUT:
		return 1.0f - (1.0f - t) * (1.0f - t);
	case SCRIPT_EASING_EASE_IN_OUT:
		return t < 0.5f ? 2.0f * t * t : 1.0f - 2.0f * (1.0f - t) * (1.0f - t);
	case SCRIPT_EASING_BOUNCE:
		if (t < 1.0f / 2.75f) {
			return 7.5625f * t * t;
		} else if (t < 2.0f / 2.75f) {
			t -= 1.5f / 2.75f;
			return 7.5625f * t * t + 0.75f;
		} else if (t < 2.5f / 2.75f) {
			t -= 2.25f / 2.75f;
			return 7.5625f * t * t + 0.9375f;
		} else {
			t -= 2.625f / 2.75f;
			return 7.5625f * t * t + 0.984375f;
		}
	case SCRIPT_EASING_ELASTIC:
		if (t == 0.0f || t == 1.0f) return t;
		return -powf(2.0f, 10.0f * (t - 1.0f)) * sinf((t - 1.1f) * 5.0f * M_PI);
	case SCRIPT_EASING_BACK:
		return t * t * (2.7f * t - 1.7f);
	default:
		return t;
	}
}

// Utility functions for string conversion
const char *timeline_type_to_string(timeline_type_t type)
{
	switch (type) {
	case TIMELINE_POSITION: return "position";
	case TIMELINE_SCALE: return "scale";
	case TIMELINE_ROTATION: return "rotation";
	case TIMELINE_OPACITY: return "opacity";
	case TIMELINE_COLOR: return "color";
	default: return "unknown";
	}
}

timeline_type_t string_to_timeline_type(const char *str)
{
	if (!str) return TIMELINE_POSITION;
	
	if (strcmp(str, "position") == 0) return TIMELINE_POSITION;
	if (strcmp(str, "scale") == 0) return TIMELINE_SCALE;
	if (strcmp(str, "rotation") == 0) return TIMELINE_ROTATION;
	if (strcmp(str, "opacity") == 0) return TIMELINE_OPACITY;
	if (strcmp(str, "color") == 0) return TIMELINE_COLOR;
	
	return TIMELINE_POSITION;
}

const char *easing_type_to_string(script_easing_type_t type)
{
	switch (type) {
	case SCRIPT_EASING_LINEAR: return "linear";
	case SCRIPT_EASING_EASE_IN: return "ease-in";
	case SCRIPT_EASING_EASE_OUT: return "ease-out";
	case SCRIPT_EASING_EASE_IN_OUT: return "ease-in-out";
	case SCRIPT_EASING_BOUNCE: return "bounce";
	case SCRIPT_EASING_ELASTIC: return "elastic";
	case SCRIPT_EASING_BACK: return "back";
	default: return "linear";
	}
}

script_easing_type_t string_to_easing_type(const char *str)
{
	if (!str) return SCRIPT_EASING_LINEAR;
	
	if (strcmp(str, "linear") == 0) return SCRIPT_EASING_LINEAR;
	if (strcmp(str, "ease-in") == 0) return SCRIPT_EASING_EASE_IN;
	if (strcmp(str, "ease-out") == 0) return SCRIPT_EASING_EASE_OUT;
	if (strcmp(str, "ease-in-out") == 0) return SCRIPT_EASING_EASE_IN_OUT;
	if (strcmp(str, "bounce") == 0) return SCRIPT_EASING_BOUNCE;
	if (strcmp(str, "elastic") == 0) return SCRIPT_EASING_ELASTIC;
	if (strcmp(str, "back") == 0) return SCRIPT_EASING_BACK;
	
	return SCRIPT_EASING_LINEAR;
}

const char *interpolation_type_to_string(interpolation_type_t type)
{
	switch (type) {
	case INTERP_LINEAR: return "linear";
	case INTERP_BEZIER: return "bezier";
	case INTERP_STEP: return "step";
	default: return "linear";
	}
}

interpolation_type_t string_to_interpolation_type(const char *str)
{
	if (!str) return INTERP_LINEAR;
	
	if (strcmp(str, "linear") == 0) return INTERP_LINEAR;
	if (strcmp(str, "bezier") == 0) return INTERP_BEZIER;
	if (strcmp(str, "step") == 0) return INTERP_STEP;
	
	return INTERP_LINEAR;
}

bool validate_script_json(const cJSON *json, char **error_message)
{
	if (!json) {
		if (error_message) *error_message = strdup("Invalid JSON object");
		return false;
	}
	
	cJSON *script_obj = cJSON_GetObjectItem(json, "script");
	if (!script_obj) {
		if (error_message) *error_message = strdup("Missing 'script' object");
		return false;
	}
	
	// Validate required fields
	cJSON *id = cJSON_GetObjectItem(script_obj, "id");
	if (!id || !cJSON_IsString(id)) {
		if (error_message) *error_message = strdup("Missing or invalid 'id' field");
		return false;
	}
	
	cJSON *duration = cJSON_GetObjectItem(script_obj, "duration");
	if (!duration || !cJSON_IsNumber(duration)) {
		if (error_message) *error_message = strdup("Missing or invalid 'duration' field");
		return false;
	}
	
	cJSON *timelines = cJSON_GetObjectItem(script_obj, "timelines");
	if (!timelines || !cJSON_IsArray(timelines)) {
		if (error_message) *error_message = strdup("Missing or invalid 'timelines' array");
		return false;
	}
	
	// Validate each timeline
	int timeline_count = cJSON_GetArraySize(timelines);
	for (int i = 0; i < timeline_count; i++) {
		cJSON *timeline = cJSON_GetArrayItem(timelines, i);
		if (!validate_timeline_json(timeline, error_message)) {
			return false;
		}
	}
	
	return true;
}

bool validate_timeline_json(const cJSON *json, char **error_message)
{
	if (!json) {
		if (error_message) *error_message = strdup("Invalid timeline object");
		return false;
	}
	
	// Check required fields
	cJSON *id = cJSON_GetObjectItem(json, "id");
	if (!id || !cJSON_IsString(id)) {
		if (error_message) *error_message = strdup("Timeline missing 'id' field");
		return false;
	}
	
	cJSON *type = cJSON_GetObjectItem(json, "type");
	if (!type || !cJSON_IsString(type)) {
		if (error_message) *error_message = strdup("Timeline missing 'type' field");
		return false;
	}
	
	cJSON *keyframes = cJSON_GetObjectItem(json, "keyframes");
	if (!keyframes || !cJSON_IsArray(keyframes)) {
		if (error_message) *error_message = strdup("Timeline missing 'keyframes' array");
		return false;
	}
	
	// Validate keyframes
	int keyframe_count = cJSON_GetArraySize(keyframes);
	for (int i = 0; i < keyframe_count; i++) {
		cJSON *keyframe = cJSON_GetArrayItem(keyframes, i);
		if (!validate_keyframe_json(keyframe, error_message)) {
			return false;
		}
	}
	
	return true;
}

bool validate_keyframe_json(const cJSON *json, char **error_message)
{
	if (!json) {
		if (error_message) *error_message = strdup("Invalid keyframe object");
		return false;
	}
	
	cJSON *time = cJSON_GetObjectItem(json, "time");
	if (!time || !cJSON_IsNumber(time)) {
		if (error_message) *error_message = strdup("Keyframe missing 'time' field");
		return false;
	}
	
	cJSON *value = cJSON_GetObjectItem(json, "value");
	if (!value || (!cJSON_IsNumber(value) && !cJSON_IsArray(value))) {
		if (error_message) *error_message = strdup("Keyframe missing or invalid 'value' field");
		return false;
	}
	
	return true;
}

const char *get_script_error_string(int error_code)
{
	switch (error_code) {
	case 0: return "No error";
	case 1: return "Invalid JSON format";
	case 2: return "Missing required fields";
	case 3: return "Invalid timeline configuration";
	case 4: return "Invalid keyframe data";
	case 5: return "Memory allocation failed";
	default: return "Unknown error";
	}
}

// Async script loading (simplified implementation)
animation_script_t *load_script_from_url(const char *script_url, script_load_callback_t callback, void *user_data)
{
	if (!script_url || !callback) {
		return NULL;
	}
	
	// In a real implementation, this would be done in a separate thread
	http_response_t *response = http_get(script_url, NULL, 0, 30);
	if (!response || response->response_code != 200) {
		callback(NULL, false, "Failed to download script", user_data);
		if (response) http_response_free(response);
		return NULL;
	}
	
	animation_script_t *script = load_script_from_json(response->data);
	http_response_free(response);
	
	if (script) {
		strncpy(script->source_url, script_url, sizeof(script->source_url) - 1);
		script->source_url[sizeof(script->source_url) - 1] = '\0';
		callback(script, true, NULL, user_data);
	} else {
		callback(NULL, false, "Failed to parse script JSON", user_data);
	}
	
	return script;
}