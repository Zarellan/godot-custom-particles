#pragma once

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/node_path.hpp>

namespace godot {

// One entry in the Sub Emitters list (like Unity's Sub Emitters module).
// `emitter` points at another ParticleSystem2D; it's resolved relative to
// the parent particle system first, then relative to the scene root.
class SubEmitter2D : public Resource {
	GDCLASS(SubEmitter2D, Resource)

public:
	enum Trigger {
		TRIGGER_BIRTH,
		TRIGGER_COLLISION,
		TRIGGER_DEATH,
	};

private:
	NodePath emitter;
	Trigger trigger = TRIGGER_DEATH;
	int count_min = 5;
	int count_max = 5;
	double probability = 1.0;
	bool inherit_color = false;
	double inherit_velocity = 0.0; // 0 = none, 1 = full parent velocity

protected:
	static void _bind_methods();

public:
	void set_emitter(const NodePath &p_v);
	NodePath get_emitter() const { return emitter; }
	void set_trigger(Trigger p_v);
	Trigger get_trigger() const { return trigger; }
	void set_count_min(int p_v);
	int get_count_min() const { return count_min; }
	void set_count_max(int p_v);
	int get_count_max() const { return count_max; }
	void set_probability(double p_v);
	double get_probability() const { return probability; }
	void set_inherit_color(bool p_v);
	bool get_inherit_color() const { return inherit_color; }
	void set_inherit_velocity(double p_v);
	double get_inherit_velocity() const { return inherit_velocity; }
};

} // namespace godot

VARIANT_ENUM_CAST(SubEmitter2D::Trigger);
