#pragma once

#include <godot_cpp/classes/button.hpp>
#include <godot_cpp/classes/editor_plugin.hpp>
#include <godot_cpp/classes/h_box_container.hpp>
#include <godot_cpp/classes/label.hpp>
#include <godot_cpp/classes/spin_box.hpp>

#include <vector>

namespace godot {

class ParticleSystem2D;

// Unity-style "Particle Effect" controls for the 2D editor.
// Selecting a ParticleSystem2D shows Play/Pause, Restart, Stop, playback
// speed, time and particle count in the 2D editor toolbar, and only the
// selected system (plus its child systems and sub-emitter targets) simulates.
class ParticleSystem2DEditorPlugin : public EditorPlugin {
	GDCLASS(ParticleSystem2DEditorPlugin, EditorPlugin)

	HBoxContainer *toolbar = nullptr;
	Button *play_button = nullptr;
	Button *restart_button = nullptr;
	Button *stop_button = nullptr;
	SpinBox *speed_spin = nullptr;
	Label *info_label = nullptr;

	ObjectID edited; // the selected ParticleSystem2D
	std::vector<ObjectID> active; // every system currently previewing because of the selection

	ParticleSystem2D *_get_edited() const;
	void _collect(ParticleSystem2D *p_root, std::vector<ParticleSystem2D *> &r_out) const;
	void _activate(ParticleSystem2D *p_ps, bool p_play);
	void _deactivate_all();
	void _update_buttons();

	void _on_play_pressed();
	void _on_restart_pressed();
	void _on_stop_pressed();
	void _on_speed_changed(double p_value);

protected:
	static void _bind_methods();
	void _notification(int p_what);

public:
	String _get_plugin_name() const override;
	bool _handles(Object *p_object) const override;
	void _edit(Object *p_object) override;
	void _make_visible(bool p_visible) override;
	void _process(double p_delta) override;
};

} // namespace godot
