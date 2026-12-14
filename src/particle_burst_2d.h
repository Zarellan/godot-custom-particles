#pragma once

#include <godot_cpp/classes/resource.hpp>

namespace godot {

// One entry in the Emission module's burst list (like Unity's Burst struct).
class ParticleBurst2D : public Resource {
	GDCLASS(ParticleBurst2D, Resource)

	double time = 0.0; // Seconds after the system starts (or loops).
	int count_min = 30;
	int count_max = 30;
	int cycles = 1; // 0 = repeat forever.
	double interval = 0.01; // Seconds between cycles.
	double probability = 1.0; // 0..1 chance each cycle fires.

protected:
	static void _bind_methods();

public:
	void set_time(double p_v);
	double get_time() const { return time; }
	void set_count_min(int p_v);
	int get_count_min() const { return count_min; }
	void set_count_max(int p_v);
	int get_count_max() const { return count_max; }
	void set_cycles(int p_v);
	int get_cycles() const { return cycles; }
	void set_interval(double p_v);
	double get_interval() const { return interval; }
	void set_probability(double p_v);
	double get_probability() const { return probability; }
};

} // namespace godot
