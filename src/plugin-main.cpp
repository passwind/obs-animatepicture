/*
OBS Image Display Plugin
Copyright (C) 2024 Developer

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License along
with this program. If not, see <https://www.gnu.org/licenses/>
*/

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>
#include "image-source.h"
#include "animation-script.h"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

// Forward declarations
extern struct obs_source_info image_display_source_info;

bool obs_module_load(void)
{
	obs_log(LOG_INFO, "Image Display Plugin loaded successfully (version %s)", PLUGIN_VERSION);
	
	// Register the image display source
	obs_register_source(&image_display_source_info);
	
	// Initialize animation script system
	if (!animation_script_init()) {
		obs_log(LOG_ERROR, "Failed to initialize animation script system");
		return false;
	}
	
	// Register hotkeys
	register_image_display_hotkeys();
	
	obs_log(LOG_INFO, "Image Display Plugin: All components initialized successfully");
	return true;
}

void obs_module_unload(void)
{
	// Cleanup animation script system
	animation_script_cleanup();
	
	// Unregister hotkeys
	unregister_image_display_hotkeys();
	
	obs_log(LOG_INFO, "Image Display Plugin unloaded");
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Advanced Image Display Plugin with Animation Scripts";
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return "Image Display Plugin";
}
