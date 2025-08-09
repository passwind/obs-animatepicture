/*
OBS Image Display Plugin - Animation Script Header
Copyright (C) 2024 Developer

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <obs-module.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <util/threading.h>

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Timeline types
typedef enum {
	TIMELINE_POSITION,
	TIMELINE_SCALE,
	TIMELINE_ROTATION,
	TIMELINE_OPACITY,
	TIMELINE_COLOR
} timeline_type_t;

// Interpolation types
typedef enum {
	INTERP_LINEAR,
	INTERP_BEZIER,
	INTERP_STEP
} interpolation_type_t;

// Easing types for scripts
typedef enum {
	SCRIPT_EASING_LINEAR,
	SCRIPT_EASING_EASE_IN,
	SCRIPT_EASING_EASE_OUT,
	SCRIPT_EASING_EASE_IN_OUT,
	SCRIPT_EASING_BOUNCE,
	SCRIPT_EASING_ELASTIC,
	SCRIPT_EASING_BACK
} script_easing_type_t;

// Keyframe structure
typedef struct {
	float time;
	struct vec4 value; // Support up to 4 components (RGBA, XYZW, etc.)
	script_easing_type_t easing;
	interpolation_type_t interpolation;
} keyframe_t;

// Timeline structure
typedef struct {
	char id[64];
	char name[256];
	timeline_type_t type;
	char target[64]; // "image", "background", etc.
	int layer;
	float start_time;
	float duration;
	keyframe_t *keyframes;
	int keyframe_count;
} script_timeline_t;

// Script variable
typedef struct {
	char name[64];
	char value[256];
	float numeric_value;
	bool is_numeric;
} script_variable_t;

// Script event
typedef struct {
	float time;
	char type[64];
	char name[64];
	char *data_json;
} script_event_t;

// Animation script structure
typedef struct {
	char id[64];
	char name[256];
	char version[32];
	char description[512];
	float duration;
	int fps;
	
	// Timelines
	script_timeline_t *timelines;
	int timeline_count;
	
	// Variables
	script_variable_t *variables;
	int variable_count;
	
	// Events
	script_event_t *events;
	int event_count;
	
	// Source data
	char source_url[1024];
	char local_path[512];
	char *raw_json_str;
} animation_script_t;

// Script execution context
typedef struct {
	animation_script_t *script;
	float current_time;
	float playback_speed;
	bool is_playing;
	bool is_looping;
	bool is_paused;
	
	// Current values
	struct vec2 current_position;
	struct vec2 current_scale;
	float current_rotation;
	float current_opacity;
	struct vec4 current_color;
	
	// Callbacks
	void (*event_callback)(script_event_t *event, void *user_data);
	void *user_data;
} script_context_t;

// Script load callback
typedef void (*script_load_callback_t)(animation_script_t *script, bool success, const char *error, void *user_data);

// Animation script system functions
bool animation_script_init(void);
void animation_script_cleanup(void);

// Script loading functions
animation_script_t *load_script_from_url(const char *script_url, script_load_callback_t callback, void *user_data);
animation_script_t *load_script_from_file(const char *file_path);
animation_script_t *load_script_from_json(const char *json_string);

// Script management
void animation_script_free(animation_script_t *script);
animation_script_t *animation_script_copy(const animation_script_t *script);
bool animation_script_validate(const animation_script_t *script, char **error_message);

// Script execution
script_context_t *script_context_create(animation_script_t *script);
void script_context_free(script_context_t *context);
bool script_context_play(script_context_t *context);
void script_context_pause(script_context_t *context);
void script_context_stop(script_context_t *context);
void script_context_seek(script_context_t *context, float time);
void script_context_update(script_context_t *context, float delta_time);

// Timeline functions
float timeline_get_value_at_time(const script_timeline_t *timeline, float time, int component);
void timeline_get_vec2_at_time(const script_timeline_t *timeline, float time, struct vec2 *result);
void timeline_get_vec4_at_time(const script_timeline_t *timeline, float time, struct vec4 *result);

// Keyframe interpolation
float interpolate_keyframes(const keyframe_t *prev, const keyframe_t *next, float time, int component);
float apply_easing(script_easing_type_t easing, float t);

// Variable system
float resolve_variable(const animation_script_t *script, const char *var_name);
bool set_variable(animation_script_t *script, const char *name, const char *value);
char *expand_variables(const animation_script_t *script, const char *input);

// JSON parsing functions (using nlohmann json internally)
animation_script_t *parse_script_json(const void *json_ptr);
script_timeline_t *parse_timeline_json(const void *json_ptr);
keyframe_t *parse_keyframe_json(const void *json_ptr);
script_variable_t *parse_variable_json(const void *json_ptr);
script_event_t *parse_event_json(const void *json_ptr);

// Validation functions
bool validate_script_json(const void *json, char **error_message);
bool validate_timeline_json(const void *json, char **error_message);
bool validate_keyframe_json(const void *json, char **error_message);

// Utility functions
const char *timeline_type_to_string(timeline_type_t type);
timeline_type_t string_to_timeline_type(const char *str);
const char *easing_type_to_string(script_easing_type_t type);
script_easing_type_t string_to_easing_type(const char *str);
const char *interpolation_type_to_string(interpolation_type_t type);
interpolation_type_t string_to_interpolation_type(const char *str);

// Error handling
const char *get_script_error_string(int error_code);

#ifdef __cplusplus
}
#endif