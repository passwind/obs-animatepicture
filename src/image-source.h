/*
OBS Image Display Plugin - Image Source Header
Copyright (C) 2024 Developer

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#pragma once

#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/image-file.h>
#include <graphics/vec2.h>
#include <graphics/vec4.h>
#include <pthread.h>

#include "animation-script.h"

#ifdef __cplusplus
extern "C" {
#endif

// Image source types
typedef enum {
	IMAGE_SOURCE_URL,
	IMAGE_SOURCE_API,
	IMAGE_SOURCE_LOCAL_FILE
} image_source_type_t;

// Animation types
typedef enum {
	ANIM_NONE,
	ANIM_FADE_IN,
	ANIM_FADE_OUT,
	ANIM_SLIDE_IN_LEFT,
	ANIM_SLIDE_IN_RIGHT,
	ANIM_SLIDE_IN_TOP,
	ANIM_SLIDE_IN_BOTTOM,
	ANIM_SLIDE_OUT_LEFT,
	ANIM_SLIDE_OUT_RIGHT,
	ANIM_SLIDE_OUT_TOP,
	ANIM_SLIDE_OUT_BOTTOM,
	ANIM_SCALE_IN,
	ANIM_SCALE_OUT,
	ANIM_ROTATE_IN,
	ANIM_ROTATE_OUT,
	ANIM_SCRIPT_BASED
} animation_type_t;

// Easing types
typedef enum {
	EASING_LINEAR,
	EASING_EASE_IN,
	EASING_EASE_OUT,
	EASING_EASE_IN_OUT,
	EASING_BOUNCE,
	EASING_ELASTIC,
	EASING_BACK
} easing_type_t;

// Animation configuration
typedef struct {
	animation_type_t type;
	float duration;
	float delay;
	struct vec2 start_pos;
	struct vec2 end_pos;
	struct vec2 start_scale;
	struct vec2 end_scale;
	float start_rotation;
	float end_rotation;
	float start_opacity;
	float end_opacity;
	easing_type_t easing;
	bool loop;
} animation_config_t;

// Image display source data
typedef struct {
	// Source configuration
	image_source_type_t source_type;
	char *url;
	char *api_endpoint;
	char *json_path;
	char *local_path;
	int refresh_interval; // seconds
	
	// Display properties
	bool visible;
	float opacity;
	struct vec2 position;
	struct vec2 scale;
	float rotation;
	
	// Animation properties
	animation_config_t entrance_anim;
	animation_config_t exit_anim;
	animation_script_t *current_script;
	bool animation_playing;
	float animation_time;
	
	// Image data
	gs_texture_t *texture;
	uint32_t width;
	uint32_t height;
	bool image_loaded;
	bool loading;
	
	// Threading
	pthread_t load_thread;
	pthread_mutex_t mutex;
	bool thread_running;
	bool stop_requested;
	
	// Hotkeys
	obs_hotkey_id show_hide_hotkey;
	obs_hotkey_id next_image_hotkey;
	obs_hotkey_id play_animation_hotkey;
	
	// Timing
	uint64_t last_update_time;
	uint64_t last_refresh_time;
} image_display_data_t;

// Function declarations
extern struct obs_source_info image_display_source_info;

// Source callbacks
static const char *image_display_get_name(void *unused);
static void *image_display_create(obs_data_t *settings, obs_source_t *source);
static void image_display_destroy(void *data);
static void image_display_update(void *data, obs_data_t *settings);
static void image_display_render(void *data, gs_effect_t *effect);
static void image_display_tick(void *data, float seconds);
static uint32_t image_display_get_width(void *data);
static uint32_t image_display_get_height(void *data);
static obs_properties_t *image_display_get_properties(void *data);
static void image_display_get_defaults(obs_data_t *settings);
static void image_display_show(void *data);
static void image_display_hide(void *data);

// Utility functions
void load_image_async(image_display_data_t *context);
void *image_load_thread(void *data);
void update_animation(image_display_data_t *context, float seconds);
float calculate_easing(easing_type_t type, float t);
void apply_animation_transform(image_display_data_t *context, animation_config_t *anim, float progress);

// Hotkey functions
void register_image_display_hotkeys(void);
void unregister_image_display_hotkeys(void);
void show_hide_hotkey_callback(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed);
void next_image_hotkey_callback(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed);
void play_animation_hotkey_callback(void *data, obs_hotkey_id id, obs_hotkey_t *hotkey, bool pressed);

#ifdef __cplusplus
}
#endif