#include "particle_system_2d_editor_plugin.h"

#include <godot_cpp/classes/editor_interface.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/classes/theme.hpp>
#include <godot_cpp/classes/v_separator.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/callable_method_pointer.hpp>

#include "particle_system_2d.h"
#include "sub_emitter_2d.h"

using namespace godot;

static Ref<Texture2D> _editor_icon(const char *p_name) {
	Ref<Theme> theme = EditorInterface::get_singleton()->get_editor_theme();
	if (theme.is_valid() && theme->has_icon(p_name, "EditorIcons")) {
		return theme->get_icon(p_name, "EditorIcons");
	}
	return Ref<Texture2D>();
}

void ParticleSystem2DEditorPlugin::_bind_methods() {}

String ParticleSystem2DEditorPlugin::_get_plugin_name() const {
	return "ParticleSystem2D";
}

void ParticleSystem2DEditorPlugin::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			toolbar = memnew(HBoxContainer);
			toolbar->add_child(memnew(VSeparator));

			play_button = memnew(Button);
			play_button->set_flat(true);
			play_button->set_tooltip_text("Play / Pause the selected particle system");
			play_button->connect("pressed", callable_mp(this, &ParticleSystem2DEditorPlugin::_on_play_pressed));
			toolbar->add_child(play_button);

			restart_button = memnew(Button);
			restart_button->set_flat(true);
			restart_button->set_button_icon(_editor_icon("Reload"));
			restart_button->set_tooltip_text("Restart");
			restart_button->connect("pressed", callable_mp(this, &ParticleSystem2DEditorPlugin::_on_restart_pressed));
			toolbar->add_child(restart_button);

			stop_button = memnew(Button);
			stop_button->set_flat(true);
			stop_button->set_button_icon(_editor_icon("Stop"));
			stop_button->set_tooltip_text("Stop and clear");
			stop_button->connect("pressed", callable_mp(this, &ParticleSystem2DEditorPlugin::_on_stop_pressed));
			toolbar->add_child(stop_button);

			Label *speed_label = memnew(Label);
			speed_label->set_text("Speed");
			toolbar->add_child(speed_label);

			speed_spin = memnew(SpinBox);
			speed_spin->set_min(0.0);
			speed_spin->set_max(10.0);
			speed_spin->set_step(0.05);
			speed_spin->set_value(1.0);
			speed_spin->set_suffix("x");
			speed_spin->set_tooltip_text("Editor playback speed (doesn't change the node)");
			speed_spin->connect("value_changed", callable_mp(this, &ParticleSystem2DEditorPlugin::_on_speed_changed));
			toolbar->add_child(speed_spin);

			info_label = memnew(Label);
			info_label->set_custom_minimum_size(Vector2(190, 0));
			toolbar->add_child(info_label);

			toolbar->hide();
			add_control_to_container(CONTAINER_CANVAS_EDITOR_MENU, toolbar);
			_update_buttons();
			set_process(true);
		} break;

		case NOTIFICATION_EXIT_TREE: {
			_deactivate_all();
			edited = ObjectID();
			if (toolbar) {
				remove_control_from_container(CONTAINER_CANVAS_EDITOR_MENU, toolbar);
				memdelete(toolbar);
				toolbar = nullptr;
			}
		} break;
	}
}

bool ParticleSystem2DEditorPlugin::_handles(Object *p_object) const {
	return Object::cast_to<ParticleSystem2D>(p_object) != nullptr;
}

void ParticleSystem2DEditorPlugin::_edit(Object *p_object) {
	ParticleSystem2D *ps = Object::cast_to<ParticleSystem2D>(p_object);
	if (ps && ObjectID(ps->get_instance_id()) == edited) {
		return; // re-selected the same node
	}
	_deactivate_all();
	edited = ps ? ObjectID(ps->get_instance_id()) : ObjectID();
	if (!ps) {
		return;
	}
	std::vector<ParticleSystem2D *> systems;
	_collect(ps, systems);
	for (ParticleSystem2D *s : systems) {
		_activate(s, s == ps || s->get_play_on_awake());
	}
	if (speed_spin) {
		speed_spin->set_value_no_signal(1.0);
	}
	_update_buttons();
}

void ParticleSystem2DEditorPlugin::_make_visible(bool p_visible) {
	if (toolbar) {
		toolbar->set_visible(p_visible);
	}
	if (!p_visible) {
		_deactivate_all();
		edited = ObjectID();
	}
}

void ParticleSystem2DEditorPlugin::_process(double p_delta) {
	if (!toolbar || !toolbar->is_visible()) {
		return;
	}
	ParticleSystem2D *ps = _get_edited();
	if (!ps) {
		info_label->set_text("");
		return;
	}
	int count = 0;
	for (const ObjectID &id : active) {
		if (ParticleSystem2D *s = Object::cast_to<ParticleSystem2D>(ObjectDB::get_instance(id))) {
			count += s->get_particle_count();
		}
	}
	info_label->set_text(vformat("Time %.2fs   Particles %d", ps->get_time(), count));
	_update_buttons();
}

// ---------------------------------------------------------------------------

ParticleSystem2D *ParticleSystem2DEditorPlugin::_get_edited() const {
	return edited.is_valid() ? Object::cast_to<ParticleSystem2D>(ObjectDB::get_instance(edited)) : nullptr;
}

// The selected system, its child systems, and any sub-emitter targets (recursively).
void ParticleSystem2DEditorPlugin::_collect(ParticleSystem2D *p_root, std::vector<ParticleSystem2D *> &r_out) const {
	std::vector<Node *> stack;
	stack.push_back(p_root);
	while (!stack.empty()) {
		Node *n = stack.back();
		stack.pop_back();
		ParticleSystem2D *ps = Object::cast_to<ParticleSystem2D>(n);
		if (ps) {
			bool seen = false;
			for (ParticleSystem2D *o : r_out) {
				if (o == ps) {
					seen = true;
					break;
				}
			}
			if (seen) {
				continue;
			}
			r_out.push_back(ps);
			TypedArray<SubEmitter2D> subs = ps->get_sub_emitters();
			for (int i = 0; i < subs.size(); i++) {
				Ref<SubEmitter2D> e = subs[i];
				if (e.is_null() || e->get_emitter().is_empty()) {
					continue;
				}
				Node *t = ps->get_node_or_null(e->get_emitter());
				if (!t && ps->get_owner()) {
					t = ps->get_owner()->get_node_or_null(e->get_emitter());
				}
				if (t) {
					stack.push_back(t);
				}
			}
		}
		for (int i = 0; i < n->get_child_count(); i++) {
			stack.push_back(n->get_child(i));
		}
	}
}

void ParticleSystem2DEditorPlugin::_activate(ParticleSystem2D *p_ps, bool p_play) {
	active.push_back(ObjectID(p_ps->get_instance_id()));
	p_ps->editor_set_selected(true, p_play);
}

void ParticleSystem2DEditorPlugin::_deactivate_all() {
	for (const ObjectID &id : active) {
		if (ParticleSystem2D *s = Object::cast_to<ParticleSystem2D>(ObjectDB::get_instance(id))) {
			s->editor_set_selected(false);
		}
	}
	active.clear();
}

void ParticleSystem2DEditorPlugin::_update_buttons() {
	if (!play_button) {
		return;
	}
	ParticleSystem2D *ps = _get_edited();
	const bool running = ps && ps->is_playing() && !ps->is_paused();
	play_button->set_button_icon(_editor_icon(running ? "Pause" : "Play"));
	play_button->set_tooltip_text(running ? "Pause" : "Play");
}

void ParticleSystem2DEditorPlugin::_on_play_pressed() {
	ParticleSystem2D *ps = _get_edited();
	if (!ps) {
		return;
	}
	const bool running = ps->is_playing() && !ps->is_paused();
	for (const ObjectID &id : active) {
		ParticleSystem2D *s = Object::cast_to<ParticleSystem2D>(ObjectDB::get_instance(id));
		if (!s) {
			continue;
		}
		if (running) {
			s->pause();
		} else if (s->is_paused()) {
			s->play(); // resume
		} else if (s == ps) {
			s->restart(); // finished or stopped: start over (sub-emitters follow on their own)
		}
	}
	_update_buttons();
}

void ParticleSystem2DEditorPlugin::_on_restart_pressed() {
	ParticleSystem2D *ps = _get_edited();
	for (const ObjectID &id : active) {
		ParticleSystem2D *s = Object::cast_to<ParticleSystem2D>(ObjectDB::get_instance(id));
		if (!s) {
			continue;
		}
		if (s == ps || s->get_play_on_awake()) {
			s->restart();
		} else {
			s->stop(true);
		}
	}
	_update_buttons();
}

void ParticleSystem2DEditorPlugin::_on_stop_pressed() {
	for (const ObjectID &id : active) {
		if (ParticleSystem2D *s = Object::cast_to<ParticleSystem2D>(ObjectDB::get_instance(id))) {
			s->stop(true);
		}
	}
	_update_buttons();
}

void ParticleSystem2DEditorPlugin::_on_speed_changed(double p_value) {
	for (const ObjectID &id : active) {
		if (ParticleSystem2D *s = Object::cast_to<ParticleSystem2D>(ObjectDB::get_instance(id))) {
			s->editor_set_speed(p_value);
		}
	}
}
