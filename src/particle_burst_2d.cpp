#include "particle_burst_2d.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

using namespace godot;

void ParticleBurst2D::set_time(double p_v) {
	time = MAX(0.0, p_v);
	emit_changed();
}

void ParticleBurst2D::set_count_min(int p_v) {
	count_min = MAX(0, p_v);
	if (count_max < count_min) {
		count_max = count_min;
	}
	emit_changed();
}

void ParticleBurst2D::set_count_max(int p_v) {
	count_max = MAX(0, p_v);
	if (count_min > count_max) {
		count_min = count_max;
	}
	emit_changed();
}

void ParticleBurst2D::set_cycles(int p_v) {
	cycles = MAX(0, p_v);
	emit_changed();
}

void ParticleBurst2D::set_interval(double p_v) {
	interval = MAX(0.001, p_v);
	emit_changed();
}

void ParticleBurst2D::set_probability(double p_v) {
	probability = CLAMP(p_v, 0.0, 1.0);
	emit_changed();
}

void ParticleBurst2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_time", "time"), &ParticleBurst2D::set_time);
	ClassDB::bind_method(D_METHOD("get_time"), &ParticleBurst2D::get_time);
	ClassDB::bind_method(D_METHOD("set_count_min", "count"), &ParticleBurst2D::set_count_min);
	ClassDB::bind_method(D_METHOD("get_count_min"), &ParticleBurst2D::get_count_min);
	ClassDB::bind_method(D_METHOD("set_count_max", "count"), &ParticleBurst2D::set_count_max);
	ClassDB::bind_method(D_METHOD("get_count_max"), &ParticleBurst2D::get_count_max);
	ClassDB::bind_method(D_METHOD("set_cycles", "cycles"), &ParticleBurst2D::set_cycles);
	ClassDB::bind_method(D_METHOD("get_cycles"), &ParticleBurst2D::get_cycles);
	ClassDB::bind_method(D_METHOD("set_interval", "interval"), &ParticleBurst2D::set_interval);
	ClassDB::bind_method(D_METHOD("get_interval"), &ParticleBurst2D::get_interval);
	ClassDB::bind_method(D_METHOD("set_probability", "probability"), &ParticleBurst2D::set_probability);
	ClassDB::bind_method(D_METHOD("get_probability"), &ParticleBurst2D::get_probability);

	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "time", PROPERTY_HINT_RANGE, "0,600,0.01,or_greater,suffix:s"), "set_time", "get_time");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "count_min", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), "set_count_min", "get_count_min");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "count_max", PROPERTY_HINT_RANGE, "0,10000,1,or_greater"), "set_count_max", "get_count_max");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "cycles", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_cycles", "get_cycles");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "interval", PROPERTY_HINT_RANGE, "0.001,60,0.001,or_greater,suffix:s"), "set_interval", "get_interval");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "probability", PROPERTY_HINT_RANGE, "0,1,0.01"), "set_probability", "get_probability");
}
