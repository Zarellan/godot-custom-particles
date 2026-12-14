#include "sub_emitter_2d.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

void SubEmitter2D::set_emitter(const NodePath &p_v) {
	emitter = p_v;
	emit_changed();
}

void SubEmitter2D::set_trigger(Trigger p_v) {
	trigger = p_v;
	emit_changed();
}

void SubEmitter2D::set_count_min(int p_v) {
	count_min = MAX(0, p_v);
	if (count_max < count_min) {
		count_max = count_min;
	}
	emit_changed();
}

void SubEmitter2D::set_count_max(int p_v) {
	count_max = MAX(0, p_v);
	if (count_min > count_max) {
		count_min = count_max;
	}
	emit_changed();
}

void SubEmitter2D::set_probability(double p_v) {
	probability = CLAMP(p_v, 0.0, 1.0);
	emit_changed();
}

void SubEmitter2D::set_inherit_color(bool p_v) {
	inherit_color = p_v;
	emit_changed();
}

void SubEmitter2D::set_inherit_velocity(double p_v) {
	inherit_velocity = p_v;
	emit_changed();
}

void SubEmitter2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_emitter", "path"), &SubEmitter2D::set_emitter);
	ClassDB::bind_method(D_METHOD("get_emitter"), &SubEmitter2D::get_emitter);
	ClassDB::bind_method(D_METHOD("set_trigger", "trigger"), &SubEmitter2D::set_trigger);
	ClassDB::bind_method(D_METHOD("get_trigger"), &SubEmitter2D::get_trigger);
	ClassDB::bind_method(D_METHOD("set_count_min", "count"), &SubEmitter2D::set_count_min);
	ClassDB::bind_method(D_METHOD("get_count_min"), &SubEmitter2D::get_count_min);
	ClassDB::bind_method(D_METHOD("set_count_max", "count"), &SubEmitter2D::set_count_max);
	ClassDB::bind_method(D_METHOD("get_count_max"), &SubEmitter2D::get_count_max);
	ClassDB::bind_method(D_METHOD("set_probability", "probability"), &SubEmitter2D::set_probability);
	ClassDB::bind_method(D_METHOD("get_probability"), &SubEmitter2D::get_probability);
	ClassDB::bind_method(D_METHOD("set_inherit_color", "enabled"), &SubEmitter2D::set_inherit_color);
	ClassDB::bind_method(D_METHOD("get_inherit_color"), &SubEmitter2D::get_inherit_color);
	ClassDB::bind_method(D_METHOD("set_inherit_velocity", "amount"), &SubEmitter2D::set_inherit_velocity);
	ClassDB::bind_method(D_METHOD("get_inherit_velocity"), &SubEmitter2D::get_inherit_velocity);

	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "emitter", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "ParticleSystem2D"), "set_emitter", "get_emitter");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "trigger", PROPERTY_HINT_ENUM, "Birth,Collision,Death"), "set_trigger", "get_trigger");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "count_min", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_count_min", "get_count_min");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "count_max", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_count_max", "get_count_max");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "probability", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_probability", "get_probability");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "inherit_color"), "set_inherit_color", "get_inherit_color");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "inherit_velocity", PROPERTY_HINT_RANGE, "-2,2,0.01,or_less,or_greater"), "set_inherit_velocity", "get_inherit_velocity");

	BIND_ENUM_CONSTANT(TRIGGER_BIRTH);
	BIND_ENUM_CONSTANT(TRIGGER_COLLISION);
	BIND_ENUM_CONSTANT(TRIGGER_DEATH);
}
