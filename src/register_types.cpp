#include "register_types.h"

#include <gdextension_interface.h>

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>

#include "particle_burst_2d.h"
#include "particle_system_2d.h"
#include "sub_emitter_2d.h"
#include "particle_system_2d_editor_plugin.h"

#include <godot_cpp/classes/editor_plugin_registration.hpp>

using namespace godot;

void initialize_custom_particles_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		// Editor-only: the Play/Pause/Restart/Stop toolbar. Loads automatically, no plugin to enable.
		GDREGISTER_INTERNAL_CLASS(ParticleSystem2DEditorPlugin);
		EditorPlugins::add_by_type<ParticleSystem2DEditorPlugin>();
		return;
	}
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	GDREGISTER_CLASS(ParticleBurst2D);
	GDREGISTER_CLASS(SubEmitter2D);
	GDREGISTER_CLASS(ParticleSystem2D);
}

void uninitialize_custom_particles_module(ModuleInitializationLevel p_level) {
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorPlugins::remove_by_type<ParticleSystem2DEditorPlugin>();
		return;
	}
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}

extern "C" {
GDExtensionBool GDE_EXPORT custom_particles_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	godot::GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);
	init_obj.register_initializer(initialize_custom_particles_module);
	init_obj.register_terminator(uninitialize_custom_particles_module);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);
	return init_obj.init();
}
}
