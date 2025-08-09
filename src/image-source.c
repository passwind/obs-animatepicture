/*
OBS Image Display Plugin - Image Source Implementation
Copyright (C) 2024 Developer

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.
*/

#include "image-source.h"
#include <obs-module.h>
#include <graphics/graphics.h>
#include <graphics/image-file.h>
#include <graphics/matrix4.h>
#include <util/threading.h>
#include <util/platform.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>

// Source callbacks
static const char *image_display_get_name(void *unused)
{
	(void)unused;
	return obs_module_text("Image Display Source");
}

static void *image_display_create(obs_data_t *settings, obs_source_t *source)
{
	(void)source;
	
	image_display_data_t *data = bzalloc(sizeof(image_display_data_t));
	if (!data) {
		return NULL;
	}
	
	// Initialize basic properties
	data->visible = true;
	data->opacity = 1.0f;
	vec2_set(&data->position, 0.0f, 0.0f);
	vec2_set(&data->scale, 1.0f, 1.0f);
	data->rotation = 0.0f;
	
	// Initialize mutex
	if (pthread_mutex_init(&data->mutex, NULL) != 0) {
		bfree(data);
		return NULL;
	}
	
	// Update with initial settings
	image_display_update(data, settings);
	
	return data;
}

static void image_display_destroy(void *data)
{
	image_display_data_t *display_data = (image_display_data_t *)data;
	if (!display_data) return;
	
	// Stop any running threads
	display_data->stop_requested = true;
	if (display_data->thread_running) {
		pthread_join(display_data->load_thread, NULL);
	}
	
	// Cleanup texture
	if (display_data->texture) {
		gs_texture_destroy(display_data->texture);
	}
	
	// Cleanup strings
	if (display_data->url) bfree(display_data->url);
	if (display_data->api_endpoint) bfree(display_data->api_endpoint);
	if (display_data->json_path) bfree(display_data->json_path);
	if (display_data->local_path) bfree(display_data->local_path);
	
	// Cleanup mutex
	pthread_mutex_destroy(&display_data->mutex);
	
	bfree(display_data);
}

static void image_display_update(void *data, obs_data_t *settings)
{
	image_display_data_t *display_data = (image_display_data_t *)data;
	if (!display_data) return;
	
	pthread_mutex_lock(&display_data->mutex);
	
	// Update source type
	const char *source_type_str = obs_data_get_string(settings, "source_type");
	if (strcmp(source_type_str, "url") == 0) {
		display_data->source_type = IMAGE_SOURCE_URL;
	} else if (strcmp(source_type_str, "api") == 0) {
		display_data->source_type = IMAGE_SOURCE_API;
	} else {
		display_data->source_type = IMAGE_SOURCE_LOCAL_FILE;
	}
	
	// Update URLs and paths
	const char *url = obs_data_get_string(settings, "image_url");
	if (display_data->url) bfree(display_data->url);
	display_data->url = url ? bstrdup(url) : NULL;
	
	const char *api_endpoint = obs_data_get_string(settings, "api_endpoint");
	if (display_data->api_endpoint) bfree(display_data->api_endpoint);
	display_data->api_endpoint = api_endpoint ? bstrdup(api_endpoint) : NULL;
	
	const char *local_path = obs_data_get_string(settings, "local_path");
	if (display_data->local_path) bfree(display_data->local_path);
	display_data->local_path = local_path ? bstrdup(local_path) : NULL;
	
	// Update display properties
	display_data->visible = obs_data_get_bool(settings, "visible");
	display_data->opacity = (float)obs_data_get_double(settings, "opacity");
	vec2_set(&display_data->position, 
			 (float)obs_data_get_double(settings, "pos_x"),
			 (float)obs_data_get_double(settings, "pos_y"));
	vec2_set(&display_data->scale,
			 (float)obs_data_get_double(settings, "scale_x"),
			 (float)obs_data_get_double(settings, "scale_y"));
	display_data->rotation = (float)obs_data_get_double(settings, "rotation");
	
	pthread_mutex_unlock(&display_data->mutex);
}

static void image_display_render(void *data, gs_effect_t *effect)
{
	(void)effect;
	
	image_display_data_t *display_data = (image_display_data_t *)data;
	if (!display_data || !display_data->visible || !display_data->texture) {
		return;
	}
	
	// Basic rendering would go here
	// For mock build, we just return
}

static void image_display_tick(void *data, float seconds)
{
	(void)seconds;
	
	image_display_data_t *display_data = (image_display_data_t *)data;
	if (!display_data) return;
	
	// Update logic would go here
}

static uint32_t image_display_get_width(void *data)
{
	image_display_data_t *display_data = (image_display_data_t *)data;
	return display_data ? display_data->width : 0;
}

static uint32_t image_display_get_height(void *data)
{
	image_display_data_t *display_data = (image_display_data_t *)data;
	return display_data ? display_data->height : 0;
}

static obs_properties_t *image_display_get_properties(void *data)
{
	(void)data;
	
	obs_properties_t *props = obs_properties_create();
	
	// Add basic properties
	obs_property_t *source_type = obs_properties_add_list(props, "source_type",
															  obs_module_text("Source Type"),
															  OBS_COMBO_TYPE_LIST,
															  OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(source_type, obs_module_text("URL"), "url");
	obs_property_list_add_string(source_type, obs_module_text("API"), "api");
	obs_property_list_add_string(source_type, obs_module_text("Local File"), "local");
	
	obs_properties_add_text(props, "image_url", obs_module_text("Image URL"), OBS_TEXT_DEFAULT);
	obs_properties_add_text(props, "api_endpoint", obs_module_text("API Endpoint"), OBS_TEXT_DEFAULT);
	obs_properties_add_path(props, "local_path", obs_module_text("Local File Path"), OBS_PATH_FILE,
							"Image Files (*.png *.jpg *.jpeg *.bmp *.gif)", NULL);
	
	obs_properties_add_bool(props, "visible", obs_module_text("Visible"));
	obs_properties_add_float_slider(props, "opacity", obs_module_text("Opacity"), 0.0, 1.0, 0.01);
	
	return props;
}

static void image_display_get_defaults(obs_data_t *settings)
{
	obs_data_set_default_string(settings, "source_type", "url");
	obs_data_set_default_bool(settings, "visible", true);
	obs_data_set_default_double(settings, "opacity", 1.0);
	obs_data_set_default_double(settings, "pos_x", 0.0);
	obs_data_set_default_double(settings, "pos_y", 0.0);
	obs_data_set_default_double(settings, "scale_x", 1.0);
	obs_data_set_default_double(settings, "scale_y", 1.0);
	obs_data_set_default_double(settings, "rotation", 0.0);
}

static void image_display_show(void *data)
{
	image_display_data_t *display_data = (image_display_data_t *)data;
	if (display_data) {
		display_data->visible = true;
	}
}

static void image_display_hide(void *data)
{
	image_display_data_t *display_data = (image_display_data_t *)data;
	if (display_data) {
		display_data->visible = false;
	}
}

// Source info structure
struct obs_source_info image_display_source_info = {
	.id = "image_display_source",
	.type = OBS_SOURCE_TYPE_INPUT,
	.output_flags = OBS_SOURCE_VIDEO,
	.get_name = image_display_get_name,
	.create = image_display_create,
	.destroy = image_display_destroy,
	.update = image_display_update,
	.video_render = image_display_render,
	.video_tick = image_display_tick,
	.get_width = image_display_get_width,
	.get_height = image_display_get_height,
	.get_properties = image_display_get_properties,
	.get_defaults = image_display_get_defaults,
	.show = image_display_show,
	.hide = image_display_hide
};