#include "particle_system_2d.h"

#include <godot_cpp/classes/capsule_shape2d.hpp>
#include <godot_cpp/classes/circle_shape2d.hpp>
#include <godot_cpp/classes/collision_polygon2d.hpp>
#include <godot_cpp/classes/collision_shape2d.hpp>
#include <godot_cpp/classes/convex_polygon_shape2d.hpp>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rectangle_shape2d.hpp>
#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/world2d.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/project_settings.hpp>
#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

static constexpr int FLOATS_PER_INSTANCE = 12; // 8 for the 2D transform + 4 for color.

// ---------------------------------------------------------------------------
// Random numbers (xorshift64*, fast and deterministic when seeded).
// ---------------------------------------------------------------------------

uint64_t ParticleSystem2D::_rand_u64() {
	rng_state ^= rng_state >> 12;
	rng_state ^= rng_state << 25;
	rng_state ^= rng_state >> 27;
	return rng_state * 0x2545F4914F6CDD1DULL;
}

float ParticleSystem2D::_randf() {
	return (float)(_rand_u64() >> 40) * (1.0f / 16777216.0f);
}

float ParticleSystem2D::_rand_range(double p_min, double p_max) {
	if (p_min == p_max) {
		return (float)p_min;
	}
	return (float)(p_min + (p_max - p_min) * _randf());
}

void ParticleSystem2D::_reseed() {
	uint64_t seed;
	if (auto_random_seed) {
		seed = (uint64_t)Time::get_singleton()->get_ticks_usec() ^ (uint64_t)(uintptr_t)this;
	} else {
		seed = (uint64_t)random_seed;
	}
	// splitmix64 so that small seeds still give well-mixed states.
	seed += 0x9E3779B97F4A7C15ULL;
	seed = (seed ^ (seed >> 30)) * 0xBF58476D1CE4E5B9ULL;
	seed = (seed ^ (seed >> 27)) * 0x94D049BB133111EBULL;
	seed ^= seed >> 31;
	rng_state = seed ? seed : 0x9E3779B97F4A7C15ULL;
}

// ---------------------------------------------------------------------------
// Noise (classic 3D Perlin; z = time so the field can scroll)
// ---------------------------------------------------------------------------

static const uint8_t PERM[512] = {
#define P151 151, 160, 137, 91, 90, 15, 131, 13, 201, 95, 96, 53, 194, 233, 7, 225, 140, 36, 103, 30, 69, 142, 8, 99, 37, 240, 21, 10, 23, 190, 6, 148, 247, 120, 234, 75, 0, 26, 197, 62, 94, 252, 219, 203, 117, 35, 11, 32, 57, 177, 33, 88, 237, 149, 56, 87, 174, 20, 125, 136, 171, 168, 68, 175, 74, 165, 71, 134, 139, 48, 27, 166, 77, 146, 158, 231, 83, 111, 229, 122, 60, 211, 133, 230, 220, 105, 92, 41, 55, 46, 245, 40, 244, 102, 143, 54, 65, 25, 63, 161, 1, 216, 80, 73, 209, 76, 132, 187, 208, 89, 18, 169, 200, 196, 135, 130, 116, 188, 159, 86, 164, 100, 109, 198, 173, 186, 3, 64, 52, 217, 226, 250, 124, 123, 5, 202, 38, 147, 118, 126, 255, 82, 85, 212, 207, 206, 59, 227, 47, 16, 58, 17, 182, 189, 28, 42, 223, 183, 170, 213, 119, 248, 152, 2, 44, 154, 163, 70, 221, 153, 101, 155, 167, 43, 172, 9, 129, 22, 39, 253, 19, 98, 108, 110, 79, 113, 224, 232, 178, 185, 112, 104, 218, 246, 97, 228, 251, 34, 242, 193, 238, 210, 144, 12, 191, 179, 162, 241, 81, 51, 145, 235, 249, 14, 239, 107, 49, 192, 214, 31, 181, 199, 106, 157, 184, 84, 204, 176, 115, 121, 50, 45, 127, 4, 150, 254, 138, 236, 205, 93, 222, 114, 67, 29, 24, 72, 243, 141, 128, 195, 78, 66, 215, 61, 156, 180
	P151, P151
#undef P151
};

static inline float _fade(float t) {
	return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f);
}

static inline float _grad(int h, float x, float y, float z) {
	h &= 15;
	float u = h < 8 ? x : y;
	float v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
	return ((h & 1) ? -u : u) + ((h & 2) ? -v : v);
}

float ParticleSystem2D::_noise3(float p_x, float p_y, float p_z) {
	float fx = std::floor(p_x), fy = std::floor(p_y), fz = std::floor(p_z);
	int X = (int)fx & 255, Y = (int)fy & 255, Z = (int)fz & 255;
	float x = p_x - fx, y = p_y - fy, z = p_z - fz;
	float u = _fade(x), v = _fade(y), w = _fade(z);
	int A = PERM[X] + Y, AA = PERM[A] + Z, AB = PERM[A + 1] + Z;
	int B = PERM[X + 1] + Y, BA = PERM[B] + Z, BB = PERM[B + 1] + Z;
	auto lerp = [](float a, float b, float t) { return a + (b - a) * t; };
	return lerp(lerp(lerp(_grad(PERM[AA], x, y, z), _grad(PERM[BA], x - 1, y, z), u),
						lerp(_grad(PERM[AB], x, y - 1, z), _grad(PERM[BB], x - 1, y - 1, z), u), v),
			lerp(lerp(_grad(PERM[AA + 1], x, y, z - 1), _grad(PERM[BA + 1], x - 1, y, z - 1), u),
					lerp(_grad(PERM[AB + 1], x, y - 1, z - 1), _grad(PERM[BB + 1], x - 1, y - 1, z - 1), u), v),
			w);
}

// Fractal noise in roughly [-1, 1].
float ParticleSystem2D::_fbm(float p_x, float p_y, float p_z) const {
	float sum = 0.0f, amp = 1.0f, norm = 0.0f, freq = 1.0f;
	const int oct = CLAMP(noise_octaves, 1, 4);
	for (int o = 0; o < oct; o++) {
		sum += _noise3(p_x * freq, p_y * freq, p_z) * amp;
		norm += amp;
		amp *= (float)noise_octave_multiplier;
		freq *= (float)noise_octave_scale;
	}
	return norm > 0.0f ? CLAMP(sum / norm * 1.4f, -1.0f, 1.0f) : 0.0f;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

ParticleSystem2D::ParticleSystem2D() {
	for (int i = 0; i < LUT_SIZE; i++) {
		color_lut[i] = Color(1, 1, 1, 1);
	}
}

ParticleSystem2D::~ParticleSystem2D() {}

bool ParticleSystem2D::_is_simulating_here() const {
	return !Engine::get_singleton()->is_editor_hint() || editor_always_simulate || editor_selected;
}

void ParticleSystem2D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			_ensure_render_resources();
			set_process_internal(true);
			if (play_on_awake && _is_simulating_here()) {
				play();
			}
		} break;

		case NOTIFICATION_INTERNAL_PROCESS: {
			if (!_is_simulating_here() || paused) {
				return;
			}
			double dt = MIN(get_process_delta_time(), 0.1) * simulation_speed;
			if (Engine::get_singleton()->is_editor_hint()) {
				dt *= editor_speed;
			}
			if (dt > 0.0) {
				_simulate(dt, true);
			}
		} break;

		case NOTIFICATION_DRAW: {
			if (trail_mesh.is_valid() && trail_mesh_has_data) {
				draw_mesh(trail_mesh, trails_texture); // trails behind particles
			}
			if (particle_mesh_has_data && particle_mesh.is_valid()) {
				draw_mesh(particle_mesh, renderer_texture);
			} else if (multimesh.is_valid() && !particles.empty()) {
				draw_multimesh(multimesh, renderer_texture);
			}
			if (shape_show_gizmo && editor_selected && Engine::get_singleton()->is_editor_hint()) {
				_draw_gizmo();
			}
		} break;
	}
}

// ---------------------------------------------------------------------------
// Playback API
// ---------------------------------------------------------------------------

void ParticleSystem2D::play() {
	if (playing && paused) {
		paused = false; // Resume.
		return;
	}
	if (playing && emitting) {
		return;
	}

	_reseed();
	playing = true;
	paused = false;
	emitting = true;
	system_time = 0.0;
	emit_accum = 0.0;
	distance_accum = 0.0;
	has_last_pos = false;
	_reset_bursts();
	delay_remaining = _rand_range(start_delay_min, MAX(start_delay_min, start_delay_max));

	if (prewarm && looping) {
		// Run one full cycle instantly so the effect starts "already going".
		delay_remaining = 0.0;
		const double step = 1.0 / 30.0;
		for (double t = 0.0; t < duration; t += step) {
			_simulate(step, false);
		}
	}
	_update_render();
}

void ParticleSystem2D::stop(bool p_clear) {
	emitting = false;
	paused = false;
	if (p_clear) {
		particles.clear();
		_clear_trails();
		playing = false;
		_update_render();
	}
}

void ParticleSystem2D::pause() {
	if (playing) {
		paused = true;
	}
}

void ParticleSystem2D::clear() {
	particles.clear();
	_clear_trails();
	_update_render();
}

void ParticleSystem2D::restart() {
	stop(true);
	play();
}

void ParticleSystem2D::emit(int p_count) {
	if (p_count <= 0) {
		return;
	}
	Vector2 origin = get_global_position();
	_spawn(p_count, origin, origin, false);
	_update_render();
}

void ParticleSystem2D::emit_at(const Vector2 &p_global_position, int p_count, const Vector2 &p_velocity, const Color &p_color) {
	if (p_count <= 0) {
		return;
	}
	const Transform2D gxf = is_inside_tree() ? get_global_transform() : get_transform();
	const bool world = simulation_space == SPACE_WORLD;
	Transform2D xf;
	Vector2 vel = p_velocity;
	if (world) {
		xf = gxf;
		xf.set_origin(p_global_position);
	} else {
		Transform2D inv = gxf.affine_inverse();
		xf.set_origin(inv.xform(p_global_position));
		vel = inv.basis_xform(p_velocity);
	}
	for (int k = 0; k < p_count; k++) {
		if ((int)particles.size() >= max_particles) {
			break;
		}
		_spawn_one(xf);
		Particle &p = particles.back();
		p.vel += vel;
		p.move_vel = p.vel;
		p.color = p.color * p_color;
	}
}

void ParticleSystem2D::simulate(double p_time) {
	const double step = 1.0 / 60.0;
	double remaining = MAX(0.0, p_time);
	while (remaining > 0.0) {
		double dt = MIN(step, remaining);
		_simulate(dt, false);
		remaining -= dt;
	}
	_update_render();
}

// ---------------------------------------------------------------------------
// Simulation
// ---------------------------------------------------------------------------

void ParticleSystem2D::_reset_bursts() {
	burst_cycles_done.assign(emission_bursts.size(), 0);
}

void ParticleSystem2D::_simulate(double p_dt, bool p_render) {
	const Transform2D gxf = is_inside_tree() ? get_global_transform() : get_transform();
	const Vector2 cur_origin = gxf.get_origin();
	if (!has_last_pos) {
		last_global_pos = cur_origin;
		has_last_pos = true;
	}
	const Vector2 prev_origin = last_global_pos;

	// Gravity (Unity's "Gravity Modifier" scales the project's 2D gravity).
	Vector2 gravity;
	if (gravity_modifier != 0.0) {
		ProjectSettings *ps = ProjectSettings::get_singleton();
		double strength = ps->get_setting("physics/2d/default_gravity", 980.0);
		Vector2 dir = ps->get_setting("physics/2d/default_gravity_vector", Vector2(0, 1));
		gravity = dir * (real_t)(strength * gravity_modifier);
		if (simulation_space == SPACE_LOCAL) {
			gravity = gxf.affine_inverse().basis_xform(gravity);
		}
	}

	// How fast the emitter itself is moving (used by Inherit Velocity).
	if (p_dt > 0.0) {
		emitter_velocity = (cur_origin - prev_origin) / (real_t)p_dt;
	}

	_bake_sim_luts();
	_update_luts();
	sim_clock += p_dt;
	collision_frame++;
	const bool collide = collision_enabled;
	const int check_every = collision_quality == QUALITY_HIGH ? 1 : (collision_quality == QUALITY_MEDIUM ? 2 : 4);

	// Planes, converted into simulation space: point + unit normal (the node's "up").
	struct Plane {
		Vector2 point;
		Vector2 normal;
	};
	std::vector<Plane> planes;
	PhysicsDirectSpaceState2D *space = nullptr;
	if (collide && collision_type == COLLISION_PLANES) {
		for (int k = 0; k < collision_planes.size(); k++) {
			Node2D *n = Object::cast_to<Node2D>(get_node_or_null(collision_planes[k]));
			if (!n) {
				continue;
			}
			Transform2D pg = n->get_global_transform();
			Vector2 normal = -pg.columns[1].normalized();
			Vector2 point = pg.get_origin();
			if (simulation_space == SPACE_LOCAL) {
				Transform2D inv = gxf.affine_inverse();
				point = inv.xform(point);
				normal = inv.basis_xform(normal).normalized();
			}
			planes.push_back({ point, normal });
		}
	} else if (collide && collision_type == COLLISION_WORLD && is_inside_tree()) {
		Ref<World2D> w2d = get_world_2d();
		if (w2d.is_valid()) {
			space = w2d->get_direct_space_state();
		}
		if (space && ray_query.is_null()) {
			ray_query.instantiate();
		}
		if (ray_query.is_valid()) {
			ray_query->set_collision_mask(collision_mask);
			ray_query->set_collide_with_bodies(collision_collide_with_bodies);
			ray_query->set_collide_with_areas(collision_collide_with_areas);
		}
	}
	const bool sim_local = simulation_space == SPACE_LOCAL;

	// Trigger zones: every enabled CollisionShape2D / CollisionPolygon2D on (or directly under) each zone node.
	struct ZoneShape {
		enum Type {
			CIRCLE,
			RECT,
			CAPSULE,
			POLYGON,
		};
		Type type = CIRCLE;
		Transform2D to_shape; // global -> shape-local
		Vector2 ext; // circle: (r, -), rect: half size, capsule: (r, half segment)
		std::vector<Vector2> poly;
		ObjectID zone;
	};
	std::vector<ZoneShape> zones;
	const bool trig = triggers_enabled && is_inside_tree();
	if (trig) {
		auto add_shape_node = [&](Node *p_node, Node *p_zone) {
			if (CollisionShape2D *cs = Object::cast_to<CollisionShape2D>(p_node)) {
				Ref<Shape2D> sh = cs->get_shape();
				if (cs->is_disabled() || sh.is_null()) {
					return;
				}
				ZoneShape z;
				z.to_shape = cs->get_global_transform().affine_inverse();
				z.zone = ObjectID(p_zone->get_instance_id());
				if (Ref<CircleShape2D> c = sh; c.is_valid()) {
					z.type = ZoneShape::CIRCLE;
					z.ext = Vector2(c->get_radius(), 0);
				} else if (Ref<RectangleShape2D> r = sh; r.is_valid()) {
					z.type = ZoneShape::RECT;
					z.ext = r->get_size() * 0.5f;
				} else if (Ref<CapsuleShape2D> cap = sh; cap.is_valid()) {
					z.type = ZoneShape::CAPSULE;
					z.ext = Vector2(cap->get_radius(), MAX(0.0f, (float)cap->get_height() * 0.5f - (float)cap->get_radius()));
				} else if (Ref<ConvexPolygonShape2D> cp = sh; cp.is_valid()) {
					z.type = ZoneShape::POLYGON;
					PackedVector2Array pts = cp->get_points();
					z.poly.assign(pts.ptr(), pts.ptr() + pts.size());
				} else {
					return; // unsupported shape type
				}
				zones.push_back(z);
			} else if (CollisionPolygon2D *cp2 = Object::cast_to<CollisionPolygon2D>(p_node)) {
				if (cp2->is_disabled()) {
					return;
				}
				ZoneShape z;
				z.type = ZoneShape::POLYGON;
				z.to_shape = cp2->get_global_transform().affine_inverse();
				z.zone = ObjectID(p_zone->get_instance_id());
				PackedVector2Array pts = cp2->get_polygon();
				z.poly.assign(pts.ptr(), pts.ptr() + pts.size());
				zones.push_back(z);
			}
		};
		for (int k = 0; k < triggers_zones.size(); k++) {
			Node *zn = get_node_or_null(triggers_zones[k]);
			if (!zn) {
				continue;
			}
			add_shape_node(zn, zn);
			for (int c = 0; c < zn->get_child_count(); c++) {
				add_shape_node(zn->get_child(c), zn);
			}
		}
	}
	// Returns the zone a global point (with radius) is inside, or an invalid ObjectID.
	auto find_zone = [&](const Vector2 &p_global, float p_radius) -> ObjectID {
		for (const ZoneShape &z : zones) {
			const Vector2 lp = z.to_shape.xform(p_global);
			const float r = z.to_shape.basis_xform(Vector2(p_radius, 0)).length();
			bool in = false;
			switch (z.type) {
				case ZoneShape::CIRCLE:
					in = lp.length() <= z.ext.x + r;
					break;
				case ZoneShape::RECT:
					in = Math::abs(lp.x) <= z.ext.x + r && Math::abs(lp.y) <= z.ext.y + r;
					break;
				case ZoneShape::CAPSULE: {
					Vector2 closest(0, CLAMP(lp.y, -z.ext.y, z.ext.y));
					in = lp.distance_to(closest) <= z.ext.x + r;
				} break;
				case ZoneShape::POLYGON: {
					// Even-odd rule (radius is ignored for polygons).
					const size_t n = z.poly.size();
					for (size_t i = 0, j = n - 1; i < n; j = i++) {
						const Vector2 &a = z.poly[i];
						const Vector2 &b = z.poly[j];
						if (((a.y > lp.y) != (b.y > lp.y)) && (lp.x < (b.x - a.x) * (lp.y - a.y) / (b.y - a.y) + a.x)) {
							in = !in;
						}
					}
				} break;
			}
			if (in) {
				return z.zone;
			}
		}
		return ObjectID();
	};
	// Queues a trigger callback; returns true if the action says "kill".
	auto trigger_action = [&](TriggerAction p_action, TriggerEvent p_event, const Particle &p, ObjectID p_zone) -> bool {
		if (p_action == TRIGGER_KILL) {
			return true;
		}
		if (p_action == TRIGGER_CALLBACK && (int)pending_events.size() < events_max_per_frame) {
			PendingEvent e;
			e.kind = PendingEvent::KIND_TRIGGER;
			e.trigger_event = (int)p_event;
			e.position = sim_local ? gxf.xform(p.pos) : p.pos;
			e.velocity = sim_local ? gxf.basis_xform(p.vel) : p.vel;
			e.collider = p_zone;
			pending_events.push_back(e);
		}
		return false;
	};

	// Applies Unity-style collision response. Returns true if the particle should die.
	auto respond = [&](Particle &p, const Vector2 &p_normal, const Object *p_collider) -> bool {
		const float speed_before = p.vel.length();
		if (speed_before > (float)collision_max_kill_speed) {
			return true;
		}
		Vector2 vn = p_normal * p.vel.dot(p_normal);
		Vector2 vt = p.vel - vn;
		p.vel = (vt - vn * (real_t)collision_bounce) * (real_t)(1.0 - CLAMP(collision_dampen, 0.0, 1.0));
		p.age += p.life * (float)CLAMP(collision_lifetime_loss, 0.0, 1.0);

		if (events_send_collision && (int)pending_events.size() < events_max_per_frame) {
			PendingEvent e;
			e.kind = PendingEvent::KIND_COLLISION;
			e.position = sim_local ? gxf.xform(p.pos) : p.pos;
			e.normal = sim_local ? gxf.basis_xform(p_normal).normalized() : p_normal;
			e.velocity = sim_local ? gxf.basis_xform(p.vel) : p.vel;
			e.collider = p_collider ? ObjectID(p_collider->get_instance_id()) : ObjectID();
			pending_events.push_back(e);
		}
		_queue_sub(SubEmitter2D::TRIGGER_COLLISION, p, gxf);
		return p.vel.length() < (float)collision_min_kill_speed || p.age >= p.life;
	};

	const bool world = simulation_space == SPACE_WORLD;
	const Transform2D inv_gxf = gxf.affine_inverse();

	// Converts a vector given in module space (Local/World) into simulation space.
	auto to_sim = [&](const Vector2 &p_v, SimulationSpace p_space) -> Vector2 {
		if (p_space == simulation_space) {
			return p_v;
		}
		return p_space == SPACE_WORLD ? inv_gxf.basis_xform(p_v) : gxf.basis_xform(p_v);
	};

	const bool vol = velocity_over_lifetime_enabled;
	const bool force = force_over_lifetime_enabled;
	const bool limit = limit_velocity_over_lifetime_enabled;
	const bool rotate = rotation_over_lifetime_enabled;
	const bool noise = noise_enabled;
	const float noise_time = (float)(sim_clock * noise_scroll_speed);
	const Vector2 vol_center = world ? gxf.xform(velocity_over_lifetime_offset) : velocity_over_lifetime_offset;
	const float dampen_keep = (float)std::pow(1.0 - CLAMP(limit_velocity_over_lifetime_dampen, 0.0, 1.0), p_dt * 60.0);

	// Update living particles (swap-remove the dead ones).
	const float fdt = (float)p_dt;
	for (size_t i = 0; i < particles.size();) {
		Particle &p = particles[i];
		p.age += fdt;
		if (p.age >= p.life) {
			_handle_death(p, gxf);
			particles[i] = particles.back();
			particles.pop_back();
			continue;
		}
		const float t = p.age / p.life;

		// Forces change the particle's real velocity (accumulates).
		Vector2 acc = gravity;
		if (force) {
			Vector2 f = force_over_lifetime_min.lerp(force_over_lifetime_max, p.r_force);
			f.x *= lut_force_x.at(t);
			f.y *= lut_force_y.at(t);
			acc += to_sim(f, force_over_lifetime_space);
		}
		p.vel += acc * fdt;

		// Limit velocity + drag.
		if (limit) {
			float max_speed = (float)limit_velocity_over_lifetime_speed * lut_limit.at(t);
			float speed = p.vel.length();
			if (speed > max_speed && speed > 0.0f) {
				float new_speed = max_speed + (speed - max_speed) * dampen_keep;
				p.vel *= new_speed / speed;
			}
			float drag = (float)limit_velocity_over_lifetime_drag * lut_drag.at(t);
			if (drag > 0.0f) {
				if (limit_velocity_over_lifetime_multiply_drag_by_velocity) {
					drag *= p.vel.length();
				}
				p.vel *= MAX(0.0f, 1.0f - drag * fdt);
			}
		}

		// Velocity over Lifetime is added on top for movement only (it doesn't accumulate), like Unity.
		Vector2 move = p.vel;
		float orbital = 0.0f;
		if (vol) {
			move *= (float)velocity_over_lifetime_speed_modifier * lut_speed_mod.at(t);

			Vector2 lin = velocity_over_lifetime_linear_min.lerp(velocity_over_lifetime_linear_max, p.r_vel);
			lin.x *= lut_vel_x.at(t);
			lin.y *= lut_vel_y.at(t);
			move += to_sim(lin, velocity_over_lifetime_space);

			float radial = Math::lerp((float)velocity_over_lifetime_radial_min, (float)velocity_over_lifetime_radial_max, p.r_shape) * lut_radial.at(t);
			if (radial != 0.0f) {
				Vector2 rel = p.pos - vol_center;
				if (rel.length_squared() > 1e-6f) {
					move += rel.normalized() * radial;
				}
			}
			orbital = (float)Math::deg_to_rad(Math::lerp(velocity_over_lifetime_orbital_min, velocity_over_lifetime_orbital_max, (double)p.r_shape)) * lut_orbital.at(t);
		}
		p.pos += move * fdt;
		if (orbital != 0.0f) {
			Vector2 before = p.pos;
			p.pos = vol_center + (p.pos - vol_center).rotated(orbital * fdt);
			move += (p.pos - before) / fdt;
		}
		// Noise: a smooth, scrolling random field that wiggles position, rotation and size.
		if (noise) {
			const float nf = (float)noise_frequency;
			const float nx = p.pos.x * nf, ny = p.pos.y * nf;
			const float strength = (float)noise_strength * lut_noise.at(t);
			if (noise_position_amount != 0.0) {
				Vector2 nv(_fbm(nx, ny, noise_time), _fbm(nx + 31.416f, ny + 47.853f, noise_time));
				Vector2 d = nv * strength * (float)noise_position_amount;
				p.pos += d * fdt;
				move += d;
			}
			if (noise_rotation_amount != 0.0) {
				p.rot += _fbm(nx + 71.37f, ny + 13.11f, noise_time) * (float)Math::deg_to_rad(noise_rotation_amount) * fdt;
			}
			if (noise_size_amount != 0.0) {
				p.noise_size = MAX(0.0f, 1.0f + _fbm(nx + 5.71f, ny + 91.3f, noise_time) * (float)noise_size_amount);
			}
		}
		p.move_vel = move;

		// Collision.
		if (collide) {
			bool killed = false;
			const float radius = 0.5f * _particle_size(p, t) * (float)collision_radius_scale;
			if (collision_type == COLLISION_PLANES) {
				for (const Plane &pl : planes) {
					float d = (p.pos - pl.point).dot(pl.normal) - radius;
					if (d < 0.0f && p.vel.dot(pl.normal) < 0.0f) {
						p.pos -= pl.normal * d; // push back out of the plane
						if (respond(p, pl.normal, nullptr)) {
							killed = true;
							break;
						}
					}
				}
			} else if (space && ((collision_frame + (uint32_t)i) % (uint32_t)check_every) == 0) {
				Vector2 from = p.check_pos;
				Vector2 to = p.pos;
				Vector2 seg = to - from;
				if (seg.length_squared() > 1e-6f) {
					Vector2 dir = seg.normalized();
					Vector2 g_from = sim_local ? gxf.xform(from) : from;
					Vector2 g_to = sim_local ? gxf.xform(to + dir * radius) : to + dir * radius;
					ray_query->set_from(g_from);
					ray_query->set_to(g_to);
					Dictionary hit = space->intersect_ray(ray_query);
					if (!hit.is_empty()) {
						Vector2 hp = hit["position"];
						Vector2 hn = hit["normal"];
						Object *collider = hit["collider"];
						if (sim_local) {
							Transform2D inv = gxf.affine_inverse();
							hp = inv.xform(hp);
							hn = inv.basis_xform(hn).normalized();
						}
						p.pos = hp + hn * radius;
						killed = respond(p, hn, collider);
					}
				}
				p.check_pos = p.pos;
			}
			if (killed) {
				p.age = p.life;
				_handle_death(p, gxf);
				particles[i] = particles.back();
				particles.pop_back();
				continue;
			}
		}

		// Triggers.
		if (trig) {
			const Vector2 gp = sim_local ? gxf.xform(p.pos) : p.pos;
			const ObjectID zone = find_zone(gp, 0.5f * _particle_size(p, t) * (float)triggers_radius_scale);
			const bool inside = zone.is_valid();
			bool kill = false;
			if (p.trig_known && inside && !p.trig_inside) {
				kill = trigger_action(triggers_enter, TRIGGER_EVENT_ENTER, p, zone);
			} else if (p.trig_known && !inside && p.trig_inside) {
				kill = trigger_action(triggers_exit, TRIGGER_EVENT_EXIT, p, p.trig_zone);
			}
			if (!kill) {
				kill = inside ? trigger_action(triggers_inside, TRIGGER_EVENT_INSIDE, p, zone)
							  : trigger_action(triggers_outside, TRIGGER_EVENT_OUTSIDE, p, ObjectID());
			}
			p.trig_inside = inside;
			p.trig_known = true;
			if (inside) {
				p.trig_zone = zone;
			}
			if (kill) {
				p.age = p.life;
				_handle_death(p, gxf);
				particles[i] = particles.back();
				particles.pop_back();
				continue;
			}
		}

		// Trails: record the path.
		if (p.trail >= 0) {
			Trail &tr = trails[p.trail];
			tr.color = _particle_color(p, t);
			tr.width = trails_size_affects_width ? _particle_size(p, t) : (float)trails_width;
			tr.particle_t = t;
			tr.span = (float)(trails_lifetime * p.life);
			_trail_push(p.trail, p.pos);
			_trail_expire(p.trail);
		}

		// Rotation over Lifetime.
		if (rotate) {
			float w = (float)Math::deg_to_rad(Math::lerp(rotation_over_lifetime_angular_velocity_min, rotation_over_lifetime_angular_velocity_max, (double)p.r_rot));
			p.rot += w * lut_rot.at(t) * fdt;
		}
		i++;
	}

	// Orphaned trails keep fading after their particle died.
	for (size_t k = 0; k < trail_orphans.size();) {
		int id = trail_orphans[k];
		_trail_expire(id);
		if (trails[id].count == 0) {
			_trail_release(id);
			trail_orphans[k] = trail_orphans.back();
			trail_orphans.pop_back();
			continue;
		}
		k++;
	}

	// Emission.
	if (playing && emitting) {
		_advance_emission(p_dt, prev_origin, cur_origin);

		if (emitting && emission_enabled && emission_rate_over_distance > 0.0 && delay_remaining <= 0.0) {
			distance_accum += prev_origin.distance_to(cur_origin) * emission_rate_over_distance;
			int n = (int)distance_accum;
			if (n > 0) {
				distance_accum -= n;
				_spawn(n, prev_origin, cur_origin, true);
			}
		}
	}
	last_global_pos = cur_origin;

	_flush_events();
	_flush_subs();

	// Finished?
	if (playing && !emitting && particles.empty() && trail_orphans.empty()) {
		playing = false;
		emit_signal("finished");
	}

	if (p_render) {
		_update_render();
	}
}

void ParticleSystem2D::_advance_emission(double p_dt, const Vector2 &p_prev_origin, const Vector2 &p_cur_origin) {
	double remaining = p_dt;

	if (delay_remaining > 0.0) {
		delay_remaining -= remaining;
		if (delay_remaining > 0.0) {
			return;
		}
		remaining = -delay_remaining;
		delay_remaining = 0.0;
	}

	int guard = 0;
	while (remaining > 1e-9 && emitting && guard++ < 64) {
		double step = MAX(0.0, MIN(remaining, duration - system_time));

		if (emission_enabled && emission_rate_over_time > 0.0) {
			emit_accum += emission_rate_over_time * step;
			int n = (int)emit_accum;
			if (n > 0) {
				emit_accum -= n;
				_spawn(n, p_prev_origin, p_cur_origin, false);
			}
		}

		system_time += step;
		remaining -= step;

		// Bursts.
		if (emission_enabled) {
			if ((int)burst_cycles_done.size() != emission_bursts.size()) {
				burst_cycles_done.resize(emission_bursts.size(), 0);
			}
			for (int i = 0; i < emission_bursts.size(); i++) {
				Ref<ParticleBurst2D> b = emission_bursts[i];
				if (b.is_null()) {
					continue;
				}
				int done = burst_cycles_done[i];
				int inner_guard = 0;
				while ((b->get_cycles() == 0 || done < b->get_cycles()) && inner_guard++ < 1000) {
					double fire_time = b->get_time() + done * b->get_interval();
					if (fire_time > system_time || fire_time >= duration) {
						break;
					}
					done++;
					if (_randf() <= b->get_probability()) {
						int count = b->get_count_min();
						if (b->get_count_max() > count) {
							count += (int)(_rand_u64() % (uint64_t)(b->get_count_max() - count + 1));
						}
						_spawn(count, p_cur_origin, p_cur_origin, false);
					}
				}
				burst_cycles_done[i] = done;
			}
		}

		// End of one cycle.
		if (system_time >= duration - 1e-9) {
			if (looping) {
				system_time = 0.0;
				_reset_bursts();
			} else {
				system_time = duration;
				emitting = false;
			}
		}
	}
}

void ParticleSystem2D::_spawn(int p_count, const Vector2 &p_prev_origin, const Vector2 &p_cur_origin, bool p_even) {
	const bool world = simulation_space == SPACE_WORLD;
	Transform2D xf;
	if (world) {
		xf = is_inside_tree() ? get_global_transform() : get_transform();
	}
	const bool moved = world && p_prev_origin != p_cur_origin;

	for (int k = 0; k < p_count; k++) {
		if ((int)particles.size() >= max_particles) {
			break;
		}
		if (moved) {
			// Spread spawns along the path the emitter moved this frame,
			// so fast-moving emitters leave a smooth stream instead of clumps.
			float f = p_even ? (float)(k + 1) / (float)p_count : _randf();
			xf.set_origin(p_prev_origin.lerp(p_cur_origin, f));
		}
		_spawn_one(xf);
	}
}

void ParticleSystem2D::_spawn_one(const Transform2D &p_emit_xform) {
	Vector2 pos;
	Vector2 outward;

	const float rand_angle = _randf() * (float)Math::TAU;
	const Vector2 random_dir(std::cos(rand_angle), std::sin(rand_angle));

	if (shape_enabled) {
		switch (shape_type) {
			case SHAPE_POINT: {
				outward = random_dir;
			} break;
			case SHAPE_CIRCLE: {
				float a = _randf() * (float)Math::deg_to_rad(shape_arc);
				float inner = 1.0f - (float)CLAMP(shape_radius_thickness, 0.0, 1.0);
				float r = (float)shape_radius * std::sqrt(inner * inner + _randf() * (1.0f - inner * inner));
				outward = Vector2(std::cos(a), std::sin(a));
				pos = outward * r;
			} break;
			case SHAPE_RECTANGLE: {
				pos = Vector2((_randf() - 0.5f) * shape_size.x, (_randf() - 0.5f) * shape_size.y);
				outward = pos.length_squared() > 1e-6f ? pos.normalized() : random_dir;
			} break;
			case SHAPE_EDGE: {
				pos = Vector2((_randf() - 0.5f) * (float)shape_length, 0.0f);
				outward = Vector2(0, -1);
			} break;
		}
		Transform2D shape_xf((real_t)Math::deg_to_rad(shape_rotation), shape_offset);
		pos = shape_xf.xform(pos);
		outward = shape_xf.basis_xform(outward);
	} else {
		outward = random_dir;
	}

	const float spread = (float)Math::deg_to_rad(shape_spread);
	Vector2 dir;
	switch (shape_direction_mode) {
		case DIRECTION_FIXED: {
			float a = (float)Math::deg_to_rad(shape_direction) + (_randf() * 2.0f - 1.0f) * spread;
			dir = Vector2(std::cos(a), std::sin(a));
		} break;
		case DIRECTION_OUTWARD: {
			dir = outward.length_squared() > 1e-6f ? outward.normalized() : random_dir;
			dir = dir.rotated((_randf() * 2.0f - 1.0f) * spread);
		} break;
		case DIRECTION_RANDOM: {
			dir = random_dir;
		} break;
	}

	Particle p;
	const float speed = _rand_range(start_speed_min, start_speed_max);
	p.pos = p_emit_xform.xform(pos);
	p.vel = p_emit_xform.basis_xform(dir * speed);
	p.age = 0.0f;
	p.life = _rand_range(start_lifetime_min, start_lifetime_max);
	p.size = _rand_range(start_size_min, start_size_max);
	p.rot = (float)Math::deg_to_rad((double)_rand_range(start_rotation_min, start_rotation_max));
	if (simulation_space == SPACE_WORLD) {
		p.rot += (float)p_emit_xform.get_rotation();
	}
	p.r_vel = _randf();
	p.r_shape = _randf();
	p.r_force = _randf();
	p.r_rot = _randf();
	if (inherit_velocity_enabled && simulation_space == SPACE_WORLD) {
		p.vel += emitter_velocity * (real_t)inherit_velocity_multiplier;
	}
	p.move_vel = p.vel;
	p.check_pos = p.pos;
	p.spawn_id = next_spawn_id++;
	if (trails_enabled && trails_mode == TRAIL_MODE_PARTICLES && _randf() < trails_ratio) {
		p.trail = _trail_alloc();
		Trail &tr = trails[p.trail];
		tr.span = (float)(trails_lifetime * p.life);
		_trail_push(p.trail, p.pos);
	}
	p.color = start_color;
	if (start_color_random.is_valid()) {
		p.color = p.color * start_color_random->sample(_randf());
	}
	p.r_sheet = _randf();
	p.noise_size = 1.0f;
	particles.push_back(p);
	if (!sub_emitters.is_empty()) {
		_queue_sub(SubEmitter2D::TRIGGER_BIRTH, p, is_inside_tree() ? get_global_transform() : get_transform());
	}
}

// ---------------------------------------------------------------------------
// Rendering (one MultiMesh, one draw call)
// ---------------------------------------------------------------------------

void ParticleSystem2D::_ensure_render_resources() {
	if (quad_mesh.is_null()) {
		quad_mesh.instantiate();
		PackedVector2Array verts;
		verts.push_back(Vector2(-0.5f, -0.5f));
		verts.push_back(Vector2(0.5f, -0.5f));
		verts.push_back(Vector2(0.5f, 0.5f));
		verts.push_back(Vector2(-0.5f, 0.5f));
		PackedVector2Array uvs;
		uvs.push_back(Vector2(0, 0));
		uvs.push_back(Vector2(1, 0));
		uvs.push_back(Vector2(1, 1));
		uvs.push_back(Vector2(0, 1));
		PackedInt32Array indices;
		indices.push_back(0);
		indices.push_back(1);
		indices.push_back(2);
		indices.push_back(0);
		indices.push_back(2);
		indices.push_back(3);
		Array arrays;
		arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = verts;
		arrays[Mesh::ARRAY_TEX_UV] = uvs;
		arrays[Mesh::ARRAY_INDEX] = indices;
		quad_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	}
	if (multimesh.is_null()) {
		multimesh.instantiate();
		multimesh->set_transform_format(MultiMesh::TRANSFORM_2D);
		multimesh->set_use_colors(true);
		multimesh->set_mesh(quad_mesh);
		mm_capacity = 0;
	}
	if (trail_mesh.is_null()) {
		trail_mesh.instantiate();
	}
}

void ParticleSystem2D::_handle_death(Particle &p_p, const Transform2D &p_gxf) {
	if (p_p.trail >= 0) {
		if (trails_die_with_particles || !trails_enabled) {
			_trail_release(p_p.trail);
		} else {
			// Keep the trail and let it fade out on its own.
			Trail &tr = trails[p_p.trail];
			tr.color = _particle_color(p_p, 1.0f);
			tr.width = trails_size_affects_width ? _particle_size(p_p, 1.0f) : (float)trails_width;
			tr.particle_t = 1.0f;
			_trail_push(p_p.trail, p_p.pos);
			tr.orphan = true;
			trail_orphans.push_back(p_p.trail);
		}
		p_p.trail = -1;
	}
	_queue_sub(SubEmitter2D::TRIGGER_DEATH, p_p, p_gxf);
	if (events_send_death && (int)pending_events.size() < events_max_per_frame) {
		const bool local = simulation_space == SPACE_LOCAL;
		PendingEvent e;
		e.position = local ? p_gxf.xform(p_p.pos) : p_p.pos;
		e.velocity = local ? p_gxf.basis_xform(p_p.vel) : p_p.vel;
		pending_events.push_back(e);
	}
}

// Signals are sent after the update loop, so scripts can safely call
// emit()/clear()/etc. from their handlers.
void ParticleSystem2D::_flush_events() {
	if (pending_events.empty()) {
		return;
	}
	std::vector<PendingEvent> events;
	events.swap(pending_events);
	for (const PendingEvent &e : events) {
		if (e.kind == PendingEvent::KIND_COLLISION) {
			Object *collider = e.collider.is_valid() ? ObjectDB::get_instance(e.collider) : nullptr;
			emit_signal("particle_collided", e.position, e.normal, e.velocity, collider);
		} else if (e.kind == PendingEvent::KIND_TRIGGER) {
			Object *zone = e.collider.is_valid() ? ObjectDB::get_instance(e.collider) : nullptr;
			emit_signal("particle_triggered", e.trigger_event, e.position, e.velocity, zone);
		} else {
			emit_signal("particle_died", e.position, e.velocity);
		}
	}
}

void ParticleSystem2D::_queue_sub(SubEmitter2D::Trigger p_trigger, const Particle &p_p, const Transform2D &p_gxf) {
	const int n = sub_emitters.size();
	for (int i = 0; i < n; i++) {
		Ref<SubEmitter2D> e = sub_emitters[i];
		if (e.is_null() || e->get_trigger() != p_trigger || e->get_emitter().is_empty()) {
			continue;
		}
		if ((int)pending_subs.size() >= sub_emitters_max_per_frame) {
			return;
		}
		if (_randf() > e->get_probability()) {
			continue;
		}
		const bool local = simulation_space == SPACE_LOCAL;
		PendingSub ps;
		ps.entry = i;
		ps.position = local ? p_gxf.xform(p_p.pos) : p_p.pos;
		ps.velocity = local ? p_gxf.basis_xform(p_p.vel) : p_p.vel;
		ps.color = _particle_color(p_p, CLAMP(p_p.age / p_p.life, 0.0f, 1.0f));
		pending_subs.push_back(ps);
	}
}

// Sub-emitter spawns happen after the update loop (same reason as events).
void ParticleSystem2D::_flush_subs() {
	if (pending_subs.empty()) {
		return;
	}
	std::vector<PendingSub> subs;
	subs.swap(pending_subs);
	for (const PendingSub &ps : subs) {
		if (ps.entry >= sub_emitters.size()) {
			continue;
		}
		Ref<SubEmitter2D> e = sub_emitters[ps.entry];
		if (e.is_null()) {
			continue;
		}
		Node *n = get_node_or_null(e->get_emitter());
		if (!n && get_owner()) {
			n = get_owner()->get_node_or_null(e->get_emitter());
		}
		ParticleSystem2D *target = Object::cast_to<ParticleSystem2D>(n);
		if (!target || target == this) {
			continue;
		}
		int count = e->get_count_min();
		if (e->get_count_max() > count) {
			count += (int)(_rand_u64() % (uint64_t)(e->get_count_max() - count + 1));
		}
		target->emit_at(ps.position, count, ps.velocity * (real_t)e->get_inherit_velocity(),
				e->get_inherit_color() ? ps.color : Color(1, 1, 1, 1));
	}
}

void ParticleSystem2D::_update_luts() {
	size_lut.bake(size_over_lifetime_enabled ? size_over_lifetime_curve : Ref<Curve>());
	const bool use_color = color_over_lifetime_enabled && color_over_lifetime_gradient.is_valid();
	const bool use_trail_life = trails_enabled && trails_color_over_lifetime.is_valid();
	const bool use_trail_along = trails_enabled && trails_color_over_trail.is_valid();
	for (int i = 0; i < LUT_SIZE; i++) {
		float t = (float)i / (float)(LUT_SIZE - 1);
		color_lut[i] = use_color ? color_over_lifetime_gradient->sample(t) : Color(1, 1, 1, 1);
		trail_life_lut[i] = use_trail_life ? trails_color_over_lifetime->sample(t) : Color(1, 1, 1, 1);
		trail_along_lut[i] = use_trail_along ? trails_color_over_trail->sample(t) : Color(1, 1, 1, 1);
	}
	lut_trail_width.bake(trails_enabled ? trails_width_over_trail : Ref<Curve>());
}

Color ParticleSystem2D::_sample_color_lut(const Color *p_lut, float p_t) {
	float t = CLAMP(p_t, 0.0f, 1.0f) * (LUT_SIZE - 1);
	int i0 = (int)t;
	int i1 = MIN(i0 + 1, LUT_SIZE - 1);
	return p_lut[i0].lerp(p_lut[i1], t - (float)i0);
}

Color ParticleSystem2D::_particle_color(const Particle &p_p, float p_t) const {
	return p_p.color * _sample_color_lut(color_lut, p_t);
}

float ParticleSystem2D::_particle_size(const Particle &p_p, float p_t) const {
	return p_p.size * p_p.noise_size * size_lut.at(CLAMP(p_t, 0.0f, 1.0f));
}

// ---------------------------------------------------------------------------
// Trails
// ---------------------------------------------------------------------------

int ParticleSystem2D::_trail_alloc() {
	int id;
	if (!trail_free.empty()) {
		id = trail_free.back();
		trail_free.pop_back();
	} else {
		id = (int)trails.size();
		trails.push_back(Trail());
		trail_points.resize(trails.size() * (size_t)trails_max_points);
	}
	trails[id] = Trail();
	return id;
}

void ParticleSystem2D::_trail_release(int p_id) {
	trails[p_id].count = 0;
	trail_free.push_back(p_id);
}

void ParticleSystem2D::_trail_push(int p_id, const Vector2 &p_pos) {
	Trail &tr = trails[p_id];
	TrailPoint *pts = &trail_points[(size_t)p_id * trails_max_points];
	if (tr.count > 0) {
		const TrailPoint &last = pts[(tr.start + tr.count - 1) % trails_max_points];
		if (last.pos.distance_squared_to(p_pos) < (real_t)(trails_minimum_vertex_distance * trails_minimum_vertex_distance)) {
			return;
		}
	}
	if (tr.count == trails_max_points) {
		tr.start = (tr.start + 1) % trails_max_points; // drop the oldest
		tr.count--;
	}
	TrailPoint &np = pts[(tr.start + tr.count) % trails_max_points];
	np.pos = p_pos;
	np.time = sim_clock;
	tr.count++;
}

void ParticleSystem2D::_trail_expire(int p_id) {
	Trail &tr = trails[p_id];
	const TrailPoint *pts = &trail_points[(size_t)p_id * trails_max_points];
	while (tr.count > 0 && sim_clock - pts[tr.start].time > tr.span) {
		tr.start = (tr.start + 1) % trails_max_points;
		tr.count--;
	}
}

void ParticleSystem2D::_clear_trails() {
	trails.clear();
	trail_points.clear();
	trail_free.clear();
	trail_orphans.clear();
	for (Particle &p : particles) {
		p.trail = -1;
	}
	trail_mesh_has_data = false;
	if (trail_mesh.is_valid()) {
		trail_mesh->clear_surfaces();
	}
}

// Builds one triangle-strip mesh for every trail (one draw call for all trails).
void ParticleSystem2D::_build_trail_mesh(const Transform2D &p_to_local, bool p_convert) {
	trail_mesh->clear_surfaces();
	trail_mesh_has_data = false;
	if (!trails_enabled) {
		return;
	}
	const bool ribbon = trails_mode == TRAIL_MODE_RIBBON;
	if (!ribbon && trails.empty()) {
		return;
	}
	if (ribbon && particles.size() < 2) {
		return;
	}

	int vcount = 0;
	int icount = 0;
	// Upper bound on strip points.
	const int max_pts = ribbon ? (int)particles.size() : (int)trails.size() * (trails_max_points + 1);
	if (trail_verts.size() < max_pts * 2) {
		trail_verts.resize(max_pts * 2);
		trail_uvs.resize(max_pts * 2);
		trail_colors.resize(max_pts * 2);
		trail_indices.resize(max_pts * 6);
	}
	Vector2 *vw = trail_verts.ptrw();
	Vector2 *uw = trail_uvs.ptrw();
	Color *cw = trail_colors.ptrw();
	int32_t *iw = trail_indices.ptrw();

	// One strip = points (sim space) + per-point "a" (0 head .. 1 tail), half width and color.
	std::vector<Vector2> pts;
	std::vector<float> along;
	std::vector<float> halfw;
	std::vector<Color> cols;

	auto emit_strip = [&]() {
		const int n = (int)pts.size();
		if (n < 2) {
			return;
		}
		float dist = 0.0f;
		const int first_v = vcount;
		Vector2 prev_local;
		for (int i = 0; i < n; i++) {
			Vector2 p = p_convert ? p_to_local.xform(pts[i]) : pts[i];
			Vector2 prev = i > 0 ? pts[i - 1] : pts[i];
			Vector2 next = i < n - 1 ? pts[i + 1] : pts[i];
			if (p_convert) {
				prev = p_to_local.xform(prev);
				next = p_to_local.xform(next);
			}
			Vector2 dir = prev - next;
			if (dir.length_squared() < 1e-8f) {
				dir = Vector2(1, 0);
			}
			Vector2 normal = dir.normalized().orthogonal();
			if (i > 0) {
				dist += p.distance_to(prev_local);
			}
			prev_local = p;

			const float a = CLAMP(along[i], 0.0f, 1.0f);
			const float u = trails_texture_mode == TRAIL_TEXTURE_TILE ? dist / (float)MAX(trails_tile_length, 0.001) : a;
			vw[vcount] = p + normal * halfw[i];
			vw[vcount + 1] = p - normal * halfw[i];
			uw[vcount] = Vector2(u, 0.0f);
			uw[vcount + 1] = Vector2(u, 1.0f);
			cw[vcount] = cols[i];
			cw[vcount + 1] = cols[i];
			vcount += 2;
		}
		for (int i = 0; i < n - 1; i++) {
			int b = first_v + i * 2;
			iw[icount++] = b;
			iw[icount++] = b + 1;
			iw[icount++] = b + 2;
			iw[icount++] = b + 1;
			iw[icount++] = b + 3;
			iw[icount++] = b + 2;
		}
	};

	if (ribbon) {
		// Group particles into ribbons, newest first, then connect them.
		const int ribbons = MAX(1, trails_ribbon_count);
		std::vector<int> order(particles.size());
		for (size_t i = 0; i < particles.size(); i++) {
			order[i] = (int)i;
		}
		std::sort(order.begin(), order.end(), [&](int x, int y) {
			const uint64_t rx = particles[x].spawn_id % (uint64_t)ribbons;
			const uint64_t ry = particles[y].spawn_id % (uint64_t)ribbons;
			if (rx != ry) {
				return rx < ry;
			}
			return particles[x].spawn_id > particles[y].spawn_id;
		});
		size_t i = 0;
		while (i < order.size()) {
			const uint64_t r = particles[order[i]].spawn_id % (uint64_t)ribbons;
			size_t j = i;
			while (j < order.size() && particles[order[j]].spawn_id % (uint64_t)ribbons == r) {
				j++;
			}
			const int n = (int)(j - i);
			pts.clear();
			along.clear();
			halfw.clear();
			cols.clear();
			for (size_t k = i; k < j; k++) {
				const Particle &p = particles[order[k]];
				const float life_t = CLAMP(p.age / p.life, 0.0f, 1.0f);
				const float a = n > 1 ? (float)(k - i) / (float)(n - 1) : 0.0f;
				const float w = trails_size_affects_width ? _particle_size(p, life_t) : (float)trails_width;
				Color c = (trails_inherit_particle_color ? _particle_color(p, life_t) : Color(1, 1, 1, 1)) * _sample_color_lut(trail_life_lut, life_t);
				pts.push_back(p.pos);
				along.push_back(a);
				halfw.push_back(0.5f * w * lut_trail_width.at(a));
				cols.push_back(c * _sample_color_lut(trail_along_lut, a));
			}
			emit_strip();
			i = j;
		}
	} else {
		auto emit_trail = [&](int p_id, bool p_has_head, const Vector2 &p_head) {
			const Trail &tr = trails[p_id];
			const TrailPoint *src = &trail_points[(size_t)p_id * trails_max_points];
			const Color base = (trails_inherit_particle_color ? tr.color : Color(1, 1, 1, 1)) * _sample_color_lut(trail_life_lut, tr.particle_t);
			pts.clear();
			along.clear();
			halfw.clear();
			cols.clear();
			auto add = [&](const Vector2 &p_pos, float p_age) {
				const float a = CLAMP(p_age, 0.0f, 1.0f);
				pts.push_back(p_pos);
				along.push_back(a);
				halfw.push_back(0.5f * tr.width * lut_trail_width.at(a));
				cols.push_back(base * _sample_color_lut(trail_along_lut, a));
			};
			// Newest first: live head, then stored points from newest to oldest.
			if (p_has_head) {
				add(p_head, 0.0f);
			}
			for (int k = tr.count - 1; k >= 0; k--) {
				const TrailPoint &tp = src[(tr.start + k) % trails_max_points];
				add(tp.pos, (float)((sim_clock - tp.time) / MAX(tr.span, 0.0001f)));
			}
			emit_strip();
		};
		for (const Particle &p : particles) {
			if (p.trail >= 0) {
				emit_trail(p.trail, true, p.pos);
			}
		}
		for (int id : trail_orphans) {
			emit_trail(id, false, Vector2());
		}
	}

	if (icount == 0) {
		return;
	}
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = trail_verts.slice(0, vcount);
	arrays[Mesh::ARRAY_TEX_UV] = trail_uvs.slice(0, vcount);
	arrays[Mesh::ARRAY_COLOR] = trail_colors.slice(0, vcount);
	arrays[Mesh::ARRAY_INDEX] = trail_indices.slice(0, icount);
	trail_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	trail_mesh_has_data = true;
}

void ParticleSystem2D::_bake_sim_luts() {
	const Ref<Curve> none;
	const bool vol = velocity_over_lifetime_enabled;
	lut_vel_x.bake(vol ? velocity_over_lifetime_linear_curve_x : none);
	lut_vel_y.bake(vol ? velocity_over_lifetime_linear_curve_y : none);
	lut_orbital.bake(vol ? velocity_over_lifetime_orbital_curve : none);
	lut_radial.bake(vol ? velocity_over_lifetime_radial_curve : none);
	lut_speed_mod.bake(vol ? velocity_over_lifetime_speed_modifier_curve : none);
	const bool lim = limit_velocity_over_lifetime_enabled;
	lut_limit.bake(lim ? limit_velocity_over_lifetime_speed_curve : none);
	lut_drag.bake(lim ? limit_velocity_over_lifetime_drag_curve : none);
	const bool frc = force_over_lifetime_enabled;
	lut_force_x.bake(frc ? force_over_lifetime_curve_x : none);
	lut_force_y.bake(frc ? force_over_lifetime_curve_y : none);
	lut_rot.bake(rotation_over_lifetime_enabled ? rotation_over_lifetime_curve : none);
	lut_noise.bake(noise_enabled ? noise_strength_curve : none);
}

void ParticleSystem2D::_build_sheet_mesh(const Transform2D &p_to_local, bool p_convert, int p_count, float p_sx, float p_sy) {
	if (particle_mesh.is_null()) {
		particle_mesh.instantiate();
	}
	particle_mesh->clear_surfaces();
	particle_mesh_has_data = false;

	const int tx = MAX(1, texture_sheet_tiles_x);
	const int ty = MAX(1, texture_sheet_tiles_y);
	const bool single_row = texture_sheet_mode == SHEET_SINGLE_ROW;
	const int frames = single_row ? tx : tx * ty;
	const int start_min = CLAMP(texture_sheet_start_frame_min, 0, frames - 1);
	const int start_max = CLAMP(texture_sheet_start_frame_max, start_min, frames - 1);
	const float cycles = (float)MAX(0.0001, texture_sheet_cycles);
	lut_sheet.bake(texture_sheet_frame_over_time);

	if (pm_verts.size() < p_count * 4) {
		pm_verts.resize(p_count * 4);
		pm_uvs.resize(p_count * 4);
		pm_colors.resize(p_count * 4);
		pm_indices.resize(p_count * 6);
	}
	Vector2 *vw = pm_verts.ptrw();
	Vector2 *uw = pm_uvs.ptrw();
	Color *cw = pm_colors.ptrw();
	int32_t *iw = pm_indices.ptrw();

	static const Vector2 corners[4] = { Vector2(-0.5f, -0.5f), Vector2(0.5f, -0.5f), Vector2(0.5f, 0.5f), Vector2(-0.5f, 0.5f) };

	for (int i = 0; i < p_count; i++) {
		const Particle &p = particles[i];
		const float life_t = CLAMP(p.age / p.life, 0.0f, 1.0f);
		const float size = _particle_size(p, life_t);
		const Color c = _particle_color(p, life_t);
		float angle = p.rot;
		if (renderer_alignment == ALIGN_VELOCITY && p.move_vel.length_squared() > 1e-6f) {
			angle = p.move_vel.angle();
		}
		Transform2D xf(angle, Vector2(size * p_sx, size * p_sy), 0.0f, p.pos);
		if (p_convert) {
			xf = p_to_local * xf;
		}

		// Which frame?
		const int start = start_min + MIN((int)(p.r_sheet * (float)(start_max - start_min + 1)), start_max - start_min);
		int frame;
		if (texture_sheet_time_mode == SHEET_TIME_FPS) {
			frame = start + (int)(p.age * (float)texture_sheet_fps);
		} else {
			float phase = (lut_sheet.active ? lut_sheet.at(life_t) : life_t) * cycles;
			int f = (int)(phase * (float)frames);
			int last = (int)std::ceil(cycles * (float)frames) - 1;
			frame = start + MIN(f, MAX(last, 0));
		}
		frame = ((frame % frames) + frames) % frames;

		int col, row;
		if (single_row) {
			col = frame;
			if (texture_sheet_random_row) {
				float r2 = p.r_sheet * 7.31f;
				r2 -= std::floor(r2);
				row = MIN((int)(r2 * (float)ty), ty - 1);
			} else {
				row = CLAMP(texture_sheet_row, 0, ty - 1);
			}
		} else {
			col = frame % tx;
			row = frame / tx;
		}
		const float u0 = (float)col / (float)tx, u1 = (float)(col + 1) / (float)tx;
		const float v0 = (float)row / (float)ty, v1 = (float)(row + 1) / (float)ty;

		const int b = i * 4;
		for (int k = 0; k < 4; k++) {
			vw[b + k] = xf.xform(corners[k]);
			cw[b + k] = c;
		}
		uw[b + 0] = Vector2(u0, v0);
		uw[b + 1] = Vector2(u1, v0);
		uw[b + 2] = Vector2(u1, v1);
		uw[b + 3] = Vector2(u0, v1);
		const int ib = i * 6;
		iw[ib + 0] = b;
		iw[ib + 1] = b + 1;
		iw[ib + 2] = b + 2;
		iw[ib + 3] = b;
		iw[ib + 4] = b + 2;
		iw[ib + 5] = b + 3;
	}

	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = pm_verts.slice(0, p_count * 4);
	arrays[Mesh::ARRAY_TEX_UV] = pm_uvs.slice(0, p_count * 4);
	arrays[Mesh::ARRAY_COLOR] = pm_colors.slice(0, p_count * 4);
	arrays[Mesh::ARRAY_INDEX] = pm_indices.slice(0, p_count * 6);
	particle_mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays);
	particle_mesh_has_data = true;
}

void ParticleSystem2D::_update_render() {
	_ensure_render_resources();

	const int count = MIN((int)particles.size(), max_particles);

	_update_luts();

	const bool world = simulation_space == SPACE_WORLD;
	Transform2D inv;
	if (world && is_inside_tree()) {
		inv = get_global_transform().affine_inverse();
	}

	_build_trail_mesh(inv, world);

	if (count == 0) {
		multimesh->set_visible_instance_count(0);
		particle_mesh_has_data = false;
		queue_redraw();
		return;
	}

	// Keep the texture's (or one tile's) aspect ratio; "size" is the longest side in pixels.
	float sx = 1.0f, sy = 1.0f;
	if (renderer_texture.is_valid()) {
		Vector2 ts = renderer_texture->get_size();
		if (texture_sheet_enabled) {
			ts.x /= (real_t)MAX(1, texture_sheet_tiles_x);
			ts.y /= (real_t)MAX(1, texture_sheet_tiles_y);
		}
		if (ts.x > 0 && ts.y > 0) {
			if (ts.x >= ts.y) {
				sy = ts.y / ts.x;
			} else {
				sx = ts.x / ts.y;
			}
		}
	}

	if (texture_sheet_enabled) {
		// Each particle needs its own UVs, so build plain quads instead of the MultiMesh.
		// This works with any texture and with custom shaders (UV/COLOR as usual).
		multimesh->set_visible_instance_count(0);
		_build_sheet_mesh(inv, world, count, sx, sy);
		queue_redraw();
		return;
	}
	particle_mesh_has_data = false;

	// Grow/shrink the MultiMesh in powers of two so we only upload what's alive.
	int wanted = 16;
	while (wanted < count) {
		wanted *= 2;
	}
	if (wanted > mm_capacity || wanted * 4 <= mm_capacity) {
		mm_capacity = wanted;
		multimesh->set_instance_count(mm_capacity);
		buffer.resize((int64_t)mm_capacity * FLOATS_PER_INSTANCE);
	}

	float *w = buffer.ptrw();
	for (int i = 0; i < count; i++) {
		const Particle &p = particles[i];
		const float life_t = CLAMP(p.age / p.life, 0.0f, 1.0f);
		float size = _particle_size(p, life_t);
		Color c = _particle_color(p, life_t);

		float angle = p.rot;
		if (renderer_alignment == ALIGN_VELOCITY && p.move_vel.length_squared() > 1e-6f) {
			angle = p.move_vel.angle();
		}

		Transform2D xf(angle, Vector2(size * sx, size * sy), 0.0f, p.pos);
		if (world) {
			xf = inv * xf;
		}

		float *d = w + (int64_t)i * FLOATS_PER_INSTANCE;
		d[0] = xf.columns[0].x;
		d[1] = xf.columns[1].x;
		d[2] = 0.0f;
		d[3] = xf.columns[2].x;
		d[4] = xf.columns[0].y;
		d[5] = xf.columns[1].y;
		d[6] = 0.0f;
		d[7] = xf.columns[2].y;
		d[8] = c.r;
		d[9] = c.g;
		d[10] = c.b;
		d[11] = c.a;
	}

	multimesh->set_buffer(buffer);
	multimesh->set_visible_instance_count(count);
	queue_redraw();
}

void ParticleSystem2D::_draw_gizmo() {
	const Color c(0.45f, 0.8f, 1.0f, 0.85f);
	const Color faint(0.45f, 0.8f, 1.0f, 0.35f);

	if (shape_enabled) {
		draw_set_transform(shape_offset, (real_t)Math::deg_to_rad(shape_rotation), Vector2(1, 1));
		switch (shape_type) {
			case SHAPE_POINT: {
				draw_circle(Vector2(), 3.0f, c);
			} break;
			case SHAPE_CIRCLE: {
				float arc = (float)Math::deg_to_rad(shape_arc);
				draw_arc(Vector2(), (real_t)shape_radius, 0.0f, arc, 64, c, 1.0f);
				if (shape_radius_thickness < 1.0) {
					float inner = (float)(shape_radius * (1.0 - shape_radius_thickness));
					if (inner > 0.5f) {
						draw_arc(Vector2(), inner, 0.0f, arc, 64, faint, 1.0f);
					}
				}
			} break;
			case SHAPE_RECTANGLE: {
				draw_rect(Rect2(-shape_size * 0.5f, shape_size), c, false, 1.0f);
			} break;
			case SHAPE_EDGE: {
				draw_line(Vector2(-(real_t)shape_length * 0.5f, 0), Vector2((real_t)shape_length * 0.5f, 0), c, 1.0f);
			} break;
		}
		draw_set_transform(Vector2(), 0.0f, Vector2(1, 1));
	}

	// Collision planes: draw each one as a long line with a small normal tick.
	if (collision_enabled && collision_type == COLLISION_PLANES && is_inside_tree()) {
		const Color pc(1.0f, 0.55f, 0.3f, 0.8f);
		const Transform2D inv = get_global_transform().affine_inverse();
		for (int k = 0; k < collision_planes.size(); k++) {
			Node2D *n = Object::cast_to<Node2D>(get_node_or_null(collision_planes[k]));
			if (!n) {
				continue;
			}
			Transform2D pg = n->get_global_transform();
			Vector2 o = inv.xform(pg.get_origin());
			Vector2 along = inv.basis_xform(pg.columns[0]).normalized() * 2000.0f;
			Vector2 up = inv.basis_xform(-pg.columns[1]).normalized() * 20.0f;
			draw_line(o - along, o + along, pc, 1.0f);
			draw_line(o, o + up, pc, 2.0f);
		}
	}

	if (shape_direction_mode == DIRECTION_FIXED) {
		const float len = 40.0f;
		const float a = (float)Math::deg_to_rad(shape_direction);
		const float s = (float)Math::deg_to_rad(shape_spread);
		draw_line(Vector2(), Vector2(std::cos(a), std::sin(a)) * len, c, 1.0f);
		if (shape_spread > 0.0) {
			draw_line(Vector2(), Vector2(std::cos(a - s), std::sin(a - s)) * len, faint, 1.0f);
			draw_line(Vector2(), Vector2(std::cos(a + s), std::sin(a + s)) * len, faint, 1.0f);
		}
	}
}

// ---------------------------------------------------------------------------
// Setters that need side effects
// ---------------------------------------------------------------------------

void ParticleSystem2D::set_duration(double p_v) {
	duration = MAX(0.05, p_v);
}

void ParticleSystem2D::set_simulation_space(SimulationSpace p_v) {
	if (simulation_space == p_v) {
		return;
	}
	simulation_space = p_v;
	particles.clear(); // Stored positions are in the old space.
	_clear_trails();
	if (is_inside_tree()) {
		_update_render();
	}
}

void ParticleSystem2D::set_max_particles(int p_v) {
	max_particles = MAX(1, p_v);
	if ((int)particles.size() > max_particles) {
		particles.resize(max_particles);
		_clear_trails();
	}
}

void ParticleSystem2D::set_editor_always_simulate(bool p_v) {
	editor_always_simulate = p_v;
	if (!Engine::get_singleton()->is_editor_hint() || !is_inside_tree() || editor_selected) {
		return;
	}
	if (editor_always_simulate) {
		if (play_on_awake) {
			restart();
		}
	} else {
		stop(true);
	}
}

// Like Unity: selecting a particle system in the editor plays it, deselecting stops and clears it.
void ParticleSystem2D::editor_set_selected(bool p_selected, bool p_play) {
	if (editor_selected == p_selected) {
		return;
	}
	editor_selected = p_selected;
	if (!Engine::get_singleton()->is_editor_hint() || !is_inside_tree()) {
		return;
	}
	queue_redraw(); // show/hide the shape gizmo
	if (editor_selected) {
		if (p_play) {
			restart();
		} else {
			stop(true); // simulate (e.g. as a sub-emitter target) but don't emit by itself
		}
	} else if (!editor_always_simulate) {
		stop(true);
		editor_speed = 1.0;
	}
}

void ParticleSystem2D::set_auto_random_seed(bool p_v) {
	auto_random_seed = p_v;
	notify_property_list_changed();
}

void ParticleSystem2D::set_random_seed(int64_t p_v) {
	random_seed = p_v;
}

void ParticleSystem2D::set_emission_bursts(const TypedArray<ParticleBurst2D> &p_v) {
	emission_bursts = p_v;
	burst_cycles_done.resize(emission_bursts.size(), 0);
}

void ParticleSystem2D::set_shape_enabled(bool p_v) {
	shape_enabled = p_v;
	queue_redraw();
}

void ParticleSystem2D::set_shape_type(ShapeType p_v) {
	shape_type = p_v;
	notify_property_list_changed();
	queue_redraw();
}

void ParticleSystem2D::set_shape_radius(double p_v) {
	shape_radius = MAX(0.0, p_v);
	queue_redraw();
}

void ParticleSystem2D::set_shape_radius_thickness(double p_v) {
	shape_radius_thickness = CLAMP(p_v, 0.0, 1.0);
	queue_redraw();
}

void ParticleSystem2D::set_shape_arc(double p_v) {
	shape_arc = CLAMP(p_v, 0.0, 360.0);
	queue_redraw();
}

void ParticleSystem2D::set_shape_size(const Vector2 &p_v) {
	shape_size = p_v.abs();
	queue_redraw();
}

void ParticleSystem2D::set_shape_length(double p_v) {
	shape_length = MAX(0.0, p_v);
	queue_redraw();
}

void ParticleSystem2D::set_shape_offset(const Vector2 &p_v) {
	shape_offset = p_v;
	queue_redraw();
}

void ParticleSystem2D::set_shape_rotation(double p_v) {
	shape_rotation = p_v;
	queue_redraw();
}

void ParticleSystem2D::set_shape_direction_mode(DirectionMode p_v) {
	shape_direction_mode = p_v;
	notify_property_list_changed();
	queue_redraw();
}

void ParticleSystem2D::set_shape_direction(double p_v) {
	shape_direction = p_v;
	queue_redraw();
}

void ParticleSystem2D::set_shape_spread(double p_v) {
	shape_spread = CLAMP(p_v, 0.0, 180.0);
	queue_redraw();
}

void ParticleSystem2D::set_shape_show_gizmo(bool p_v) {
	shape_show_gizmo = p_v;
	queue_redraw();
}

void ParticleSystem2D::set_collision_type(CollisionType p_v) {
	collision_type = p_v;
	notify_property_list_changed();
	queue_redraw();
}

void ParticleSystem2D::set_trails_enabled(bool p_v) {
	trails_enabled = p_v;
	_clear_trails();
}

void ParticleSystem2D::set_trails_max_points(int p_v) {
	trails_max_points = CLAMP(p_v, 2, 1000);
	_clear_trails(); // point storage layout changes
}

void ParticleSystem2D::set_trails_mode(TrailMode p_v) {
	trails_mode = p_v;
	_clear_trails();
	notify_property_list_changed();
}

void ParticleSystem2D::set_trails_size_affects_width(bool p_v) {
	trails_size_affects_width = p_v;
	notify_property_list_changed();
}

void ParticleSystem2D::set_renderer_texture(const Ref<Texture2D> &p_v) {
	renderer_texture = p_v;
	queue_redraw();
}

// Hide inspector fields that don't apply to the current settings.
void ParticleSystem2D::_validate_property(PropertyInfo &p_property) const {
	const String name = p_property.name;
	bool hide = false;
	if (name == "shape_radius" || name == "shape_radius_thickness" || name == "shape_arc") {
		hide = shape_type != SHAPE_CIRCLE;
	} else if (name == "shape_size") {
		hide = shape_type != SHAPE_RECTANGLE;
	} else if (name == "shape_length") {
		hide = shape_type != SHAPE_EDGE;
	} else if (name == "shape_direction") {
		hide = shape_direction_mode != DIRECTION_FIXED;
	} else if (name == "shape_spread") {
		hide = shape_direction_mode == DIRECTION_RANDOM;
	} else if (name == "collision_planes") {
		hide = collision_type != COLLISION_PLANES;
	} else if (name == "collision_mask" || name == "collision_collide_with_bodies" || name == "collision_collide_with_areas" || name == "collision_quality") {
		hide = collision_type != COLLISION_WORLD;
	} else if (name == "texture_sheet_row" || name == "texture_sheet_random_row") {
		hide = texture_sheet_mode != SHEET_SINGLE_ROW || (name == "texture_sheet_row" && texture_sheet_random_row);
	} else if (name == "texture_sheet_fps") {
		hide = texture_sheet_time_mode != SHEET_TIME_FPS;
	} else if (name == "texture_sheet_frame_over_time" || name == "texture_sheet_cycles") {
		hide = texture_sheet_time_mode != SHEET_TIME_LIFETIME;
	} else if (name == "trails_ribbon_count") {
		hide = trails_mode != TRAIL_MODE_RIBBON;
	} else if (name == "trails_ratio" || name == "trails_lifetime" || name == "trails_minimum_vertex_distance" || name == "trails_max_points" || name == "trails_die_with_particles") {
		hide = trails_mode != TRAIL_MODE_PARTICLES;
	} else if (name == "trails_width") {
		hide = trails_size_affects_width;
	} else if (name == "trails_tile_length") {
		hide = trails_texture_mode != TRAIL_TEXTURE_TILE;
	} else if (name == "random_seed") {
		hide = auto_random_seed;
	}
	if (hide) {
		p_property.usage = PROPERTY_USAGE_NO_EDITOR;
	}
}

// ---------------------------------------------------------------------------
// Bindings
// ---------------------------------------------------------------------------

#define BIND_PROP(m_type, m_name, ...)                                                               \
	ClassDB::bind_method(D_METHOD("set_" #m_name, "value"), &ParticleSystem2D::set_##m_name);       \
	ClassDB::bind_method(D_METHOD("get_" #m_name), &ParticleSystem2D::get_##m_name);                \
	ADD_PROPERTY(PropertyInfo(m_type, #m_name, __VA_ARGS__), "set_" #m_name, "get_" #m_name);

void ParticleSystem2D::_bind_methods() {
	// Playback.
	ClassDB::bind_method(D_METHOD("play"), &ParticleSystem2D::play);
	ClassDB::bind_method(D_METHOD("stop", "clear"), &ParticleSystem2D::stop, DEFVAL(false));
	ClassDB::bind_method(D_METHOD("pause"), &ParticleSystem2D::pause);
	ClassDB::bind_method(D_METHOD("clear"), &ParticleSystem2D::clear);
	ClassDB::bind_method(D_METHOD("restart"), &ParticleSystem2D::restart);
	ClassDB::bind_method(D_METHOD("emit", "count"), &ParticleSystem2D::emit);
	ClassDB::bind_method(D_METHOD("emit_at", "global_position", "count", "velocity", "color"), &ParticleSystem2D::emit_at, DEFVAL(Vector2()), DEFVAL(Color(1, 1, 1, 1)));
	ClassDB::bind_method(D_METHOD("simulate", "time"), &ParticleSystem2D::simulate);
	ClassDB::bind_method(D_METHOD("is_playing"), &ParticleSystem2D::is_playing);
	ClassDB::bind_method(D_METHOD("is_paused"), &ParticleSystem2D::is_paused);
	ClassDB::bind_method(D_METHOD("is_emitting"), &ParticleSystem2D::is_emitting);
	ClassDB::bind_method(D_METHOD("get_particle_count"), &ParticleSystem2D::get_particle_count);
	ClassDB::bind_method(D_METHOD("get_time"), &ParticleSystem2D::get_time);

	ADD_SIGNAL(MethodInfo("finished"));
	ADD_SIGNAL(MethodInfo("particle_collided", PropertyInfo(Variant::VECTOR2, "position"), PropertyInfo(Variant::VECTOR2, "normal"), PropertyInfo(Variant::VECTOR2, "velocity"), PropertyInfo(Variant::OBJECT, "collider")));
	ADD_SIGNAL(MethodInfo("particle_triggered", PropertyInfo(Variant::INT, "event"), PropertyInfo(Variant::VECTOR2, "position"), PropertyInfo(Variant::VECTOR2, "velocity"), PropertyInfo(Variant::OBJECT, "zone")));
	ADD_SIGNAL(MethodInfo("particle_died", PropertyInfo(Variant::VECTOR2, "position"), PropertyInfo(Variant::VECTOR2, "velocity")));

	const String deg = "-720,720,0.1,or_less,or_greater,degrees";

	// Main.
	ADD_GROUP("Main", "");
	BIND_PROP(Variant::FLOAT, duration, PROPERTY_HINT_RANGE, "0.05,600,0.01,or_greater,suffix:s");
	BIND_PROP(Variant::BOOL, looping, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::BOOL, prewarm, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::FLOAT, start_delay_min, PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s");
	BIND_PROP(Variant::FLOAT, start_delay_max, PROPERTY_HINT_RANGE, "0,60,0.01,or_greater,suffix:s");
	BIND_PROP(Variant::FLOAT, start_lifetime_min, PROPERTY_HINT_RANGE, "0.001,60,0.01,or_greater,suffix:s");
	BIND_PROP(Variant::FLOAT, start_lifetime_max, PROPERTY_HINT_RANGE, "0.001,60,0.01,or_greater,suffix:s");
	BIND_PROP(Variant::FLOAT, start_speed_min, PROPERTY_HINT_RANGE, "-2000,2000,0.1,or_less,or_greater,suffix:px/s");
	BIND_PROP(Variant::FLOAT, start_speed_max, PROPERTY_HINT_RANGE, "-2000,2000,0.1,or_less,or_greater,suffix:px/s");
	BIND_PROP(Variant::FLOAT, start_size_min, PROPERTY_HINT_RANGE, "0,512,0.1,or_greater,suffix:px");
	BIND_PROP(Variant::FLOAT, start_size_max, PROPERTY_HINT_RANGE, "0,512,0.1,or_greater,suffix:px");
	BIND_PROP(Variant::FLOAT, start_rotation_min, PROPERTY_HINT_RANGE, deg);
	BIND_PROP(Variant::FLOAT, start_rotation_max, PROPERTY_HINT_RANGE, deg);
	BIND_PROP(Variant::COLOR, start_color, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::OBJECT, start_color_random, PROPERTY_HINT_RESOURCE_TYPE, "Gradient");
	BIND_PROP(Variant::FLOAT, gravity_modifier, PROPERTY_HINT_RANGE, "-10,10,0.01,or_less,or_greater");
	BIND_PROP(Variant::INT, simulation_space, PROPERTY_HINT_ENUM, "Local,World");
	BIND_PROP(Variant::FLOAT, simulation_speed, PROPERTY_HINT_RANGE, "0,10,0.01,or_greater");
	BIND_PROP(Variant::BOOL, play_on_awake, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, max_particles, PROPERTY_HINT_RANGE, "1,100000,1,or_greater");
	BIND_PROP(Variant::BOOL, editor_always_simulate, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::BOOL, auto_random_seed, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, random_seed, PROPERTY_HINT_NONE, "");

	// Emission.
	ADD_GROUP("Emission", "emission_");
	BIND_PROP(Variant::BOOL, emission_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::FLOAT, emission_rate_over_time, PROPERTY_HINT_RANGE, "0,1000,0.1,or_greater");
	BIND_PROP(Variant::FLOAT, emission_rate_over_distance, PROPERTY_HINT_RANGE, "0,10,0.001,or_greater,suffix:/px");
	BIND_PROP(Variant::ARRAY, emission_bursts, PROPERTY_HINT_TYPE_STRING,
			String::num_int64(Variant::OBJECT) + "/" + String::num_int64(PROPERTY_HINT_RESOURCE_TYPE) + ":ParticleBurst2D");

	// Shape.
	ADD_GROUP("Shape", "shape_");
	BIND_PROP(Variant::BOOL, shape_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, shape_type, PROPERTY_HINT_ENUM, "Point,Circle,Rectangle,Edge");
	BIND_PROP(Variant::FLOAT, shape_radius, PROPERTY_HINT_RANGE, "0,1000,0.1,or_greater,suffix:px");
	BIND_PROP(Variant::FLOAT, shape_radius_thickness, PROPERTY_HINT_RANGE, "0,1,0.01");
	BIND_PROP(Variant::FLOAT, shape_arc, PROPERTY_HINT_RANGE, "0,360,0.1,degrees");
	BIND_PROP(Variant::VECTOR2, shape_size, PROPERTY_HINT_NONE, "suffix:px");
	BIND_PROP(Variant::FLOAT, shape_length, PROPERTY_HINT_RANGE, "0,2000,0.1,or_greater,suffix:px");
	BIND_PROP(Variant::VECTOR2, shape_offset, PROPERTY_HINT_NONE, "suffix:px");
	BIND_PROP(Variant::FLOAT, shape_rotation, PROPERTY_HINT_RANGE, deg);
	BIND_PROP(Variant::INT, shape_direction_mode, PROPERTY_HINT_ENUM, "Fixed,Outward,Random");
	BIND_PROP(Variant::FLOAT, shape_direction, PROPERTY_HINT_RANGE, deg);
	BIND_PROP(Variant::FLOAT, shape_spread, PROPERTY_HINT_RANGE, "0,180,0.1,degrees");
	BIND_PROP(Variant::BOOL, shape_show_gizmo, PROPERTY_HINT_NONE, "");

	const String curve = "Curve";
	const String space = "Local,World";

	// Velocity over lifetime.
	ADD_GROUP("Velocity Over Lifetime", "velocity_over_lifetime_");
	BIND_PROP(Variant::BOOL, velocity_over_lifetime_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::VECTOR2, velocity_over_lifetime_linear_min, PROPERTY_HINT_NONE, "suffix:px/s");
	BIND_PROP(Variant::VECTOR2, velocity_over_lifetime_linear_max, PROPERTY_HINT_NONE, "suffix:px/s");
	BIND_PROP(Variant::OBJECT, velocity_over_lifetime_linear_curve_x, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::OBJECT, velocity_over_lifetime_linear_curve_y, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::INT, velocity_over_lifetime_space, PROPERTY_HINT_ENUM, space);
	BIND_PROP(Variant::FLOAT, velocity_over_lifetime_orbital_min, PROPERTY_HINT_RANGE, "-1440,1440,0.1,or_less,or_greater,suffix:°/s");
	BIND_PROP(Variant::FLOAT, velocity_over_lifetime_orbital_max, PROPERTY_HINT_RANGE, "-1440,1440,0.1,or_less,or_greater,suffix:°/s");
	BIND_PROP(Variant::OBJECT, velocity_over_lifetime_orbital_curve, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::FLOAT, velocity_over_lifetime_radial_min, PROPERTY_HINT_RANGE, "-2000,2000,0.1,or_less,or_greater,suffix:px/s");
	BIND_PROP(Variant::FLOAT, velocity_over_lifetime_radial_max, PROPERTY_HINT_RANGE, "-2000,2000,0.1,or_less,or_greater,suffix:px/s");
	BIND_PROP(Variant::OBJECT, velocity_over_lifetime_radial_curve, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::VECTOR2, velocity_over_lifetime_offset, PROPERTY_HINT_NONE, "suffix:px");
	BIND_PROP(Variant::FLOAT, velocity_over_lifetime_speed_modifier, PROPERTY_HINT_RANGE, "-10,10,0.01,or_less,or_greater");
	BIND_PROP(Variant::OBJECT, velocity_over_lifetime_speed_modifier_curve, PROPERTY_HINT_RESOURCE_TYPE, curve);

	// Limit velocity over lifetime.
	ADD_GROUP("Limit Velocity Over Lifetime", "limit_velocity_over_lifetime_");
	BIND_PROP(Variant::BOOL, limit_velocity_over_lifetime_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::FLOAT, limit_velocity_over_lifetime_speed, PROPERTY_HINT_RANGE, "0,5000,0.1,or_greater,suffix:px/s");
	BIND_PROP(Variant::OBJECT, limit_velocity_over_lifetime_speed_curve, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::FLOAT, limit_velocity_over_lifetime_dampen, PROPERTY_HINT_RANGE, "0,1,0.001");
	BIND_PROP(Variant::FLOAT, limit_velocity_over_lifetime_drag, PROPERTY_HINT_RANGE, "0,20,0.0001,or_greater");
	BIND_PROP(Variant::OBJECT, limit_velocity_over_lifetime_drag_curve, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::BOOL, limit_velocity_over_lifetime_multiply_drag_by_velocity, PROPERTY_HINT_NONE, "");

	// Inherit velocity.
	ADD_GROUP("Inherit Velocity", "inherit_velocity_");
	BIND_PROP(Variant::BOOL, inherit_velocity_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::FLOAT, inherit_velocity_multiplier, PROPERTY_HINT_RANGE, "-5,5,0.01,or_less,or_greater");

	// Force over lifetime.
	ADD_GROUP("Force Over Lifetime", "force_over_lifetime_");
	BIND_PROP(Variant::BOOL, force_over_lifetime_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::VECTOR2, force_over_lifetime_min, PROPERTY_HINT_NONE, "suffix:px/s²");
	BIND_PROP(Variant::VECTOR2, force_over_lifetime_max, PROPERTY_HINT_NONE, "suffix:px/s²");
	BIND_PROP(Variant::OBJECT, force_over_lifetime_curve_x, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::OBJECT, force_over_lifetime_curve_y, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::INT, force_over_lifetime_space, PROPERTY_HINT_ENUM, space);

	// Color over lifetime.
	ADD_GROUP("Color Over Lifetime", "color_over_lifetime_");
	BIND_PROP(Variant::BOOL, color_over_lifetime_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::OBJECT, color_over_lifetime_gradient, PROPERTY_HINT_RESOURCE_TYPE, "Gradient");

	// Size over lifetime.
	ADD_GROUP("Size Over Lifetime", "size_over_lifetime_");
	BIND_PROP(Variant::BOOL, size_over_lifetime_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::OBJECT, size_over_lifetime_curve, PROPERTY_HINT_RESOURCE_TYPE, "Curve");

	// Rotation over lifetime.
	ADD_GROUP("Rotation Over Lifetime", "rotation_over_lifetime_");
	BIND_PROP(Variant::BOOL, rotation_over_lifetime_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::FLOAT, rotation_over_lifetime_angular_velocity_min, PROPERTY_HINT_RANGE, "-1440,1440,0.1,or_less,or_greater,suffix:°/s");
	BIND_PROP(Variant::FLOAT, rotation_over_lifetime_angular_velocity_max, PROPERTY_HINT_RANGE, "-1440,1440,0.1,or_less,or_greater,suffix:°/s");
	BIND_PROP(Variant::OBJECT, rotation_over_lifetime_curve, PROPERTY_HINT_RESOURCE_TYPE, curve);

	// Noise.
	ADD_GROUP("Noise", "noise_");
	BIND_PROP(Variant::BOOL, noise_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::FLOAT, noise_strength, PROPERTY_HINT_RANGE, "0,2000,0.1,or_greater,suffix:px/s");
	BIND_PROP(Variant::OBJECT, noise_strength_curve, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::FLOAT, noise_frequency, PROPERTY_HINT_RANGE, "0.0001,1,0.0001,or_greater");
	BIND_PROP(Variant::FLOAT, noise_scroll_speed, PROPERTY_HINT_RANGE, "0,10,0.01,or_greater");
	BIND_PROP(Variant::INT, noise_octaves, PROPERTY_HINT_RANGE, "1,4,1");
	BIND_PROP(Variant::FLOAT, noise_octave_multiplier, PROPERTY_HINT_RANGE, "0,1,0.01");
	BIND_PROP(Variant::FLOAT, noise_octave_scale, PROPERTY_HINT_RANGE, "1,4,0.01");
	BIND_PROP(Variant::FLOAT, noise_position_amount, PROPERTY_HINT_RANGE, "0,10,0.01,or_greater");
	BIND_PROP(Variant::FLOAT, noise_rotation_amount, PROPERTY_HINT_RANGE, "0,1440,0.1,or_greater,suffix:°/s");
	BIND_PROP(Variant::FLOAT, noise_size_amount, PROPERTY_HINT_RANGE, "0,2,0.01,or_greater");

	// Collision.
	ADD_GROUP("Collision", "collision_");
	BIND_PROP(Variant::BOOL, collision_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, collision_type, PROPERTY_HINT_ENUM, "Planes,World");
	BIND_PROP(Variant::ARRAY, collision_planes, PROPERTY_HINT_TYPE_STRING,
			String::num_int64(Variant::NODE_PATH) + "/" + String::num_int64(PROPERTY_HINT_NODE_PATH_VALID_TYPES) + ":Node2D");
	BIND_PROP(Variant::INT, collision_mask, PROPERTY_HINT_LAYERS_2D_PHYSICS);
	BIND_PROP(Variant::BOOL, collision_collide_with_bodies, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::BOOL, collision_collide_with_areas, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, collision_quality, PROPERTY_HINT_ENUM, "High,Medium,Low");
	BIND_PROP(Variant::FLOAT, collision_dampen, PROPERTY_HINT_RANGE, "0,1,0.01");
	BIND_PROP(Variant::FLOAT, collision_bounce, PROPERTY_HINT_RANGE, "0,2,0.01");
	BIND_PROP(Variant::FLOAT, collision_lifetime_loss, PROPERTY_HINT_RANGE, "0,1,0.01");
	BIND_PROP(Variant::FLOAT, collision_min_kill_speed, PROPERTY_HINT_RANGE, "0,10000,0.1,or_greater,suffix:px/s");
	BIND_PROP(Variant::FLOAT, collision_max_kill_speed, PROPERTY_HINT_RANGE, "0,100000,0.1,or_greater,suffix:px/s");
	BIND_PROP(Variant::FLOAT, collision_radius_scale, PROPERTY_HINT_RANGE, "0,10,0.01,or_greater");

	// Triggers.
	ADD_GROUP("Triggers", "triggers_");
	BIND_PROP(Variant::BOOL, triggers_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::ARRAY, triggers_zones, PROPERTY_HINT_TYPE_STRING,
			String::num_int64(Variant::NODE_PATH) + "/" + String::num_int64(PROPERTY_HINT_NODE_PATH_VALID_TYPES) + ":Node2D");
	const String actions = "Ignore,Kill,Callback";
	BIND_PROP(Variant::INT, triggers_inside, PROPERTY_HINT_ENUM, actions);
	BIND_PROP(Variant::INT, triggers_outside, PROPERTY_HINT_ENUM, actions);
	BIND_PROP(Variant::INT, triggers_enter, PROPERTY_HINT_ENUM, actions);
	BIND_PROP(Variant::INT, triggers_exit, PROPERTY_HINT_ENUM, actions);
	BIND_PROP(Variant::FLOAT, triggers_radius_scale, PROPERTY_HINT_RANGE, "0,10,0.01,or_greater");

	// Events.
	ADD_GROUP("Events", "events_");
	BIND_PROP(Variant::BOOL, events_send_collision, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::BOOL, events_send_death, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, events_max_per_frame, PROPERTY_HINT_RANGE, "0,10000,1,or_greater");

	// Sub emitters.
	ADD_GROUP("Sub Emitters", "sub_emitters_");
	BIND_PROP(Variant::ARRAY, sub_emitters, PROPERTY_HINT_TYPE_STRING,
			String::num_int64(Variant::OBJECT) + "/" + String::num_int64(PROPERTY_HINT_RESOURCE_TYPE) + ":SubEmitter2D");
	BIND_PROP(Variant::INT, sub_emitters_max_per_frame, PROPERTY_HINT_RANGE, "0,10000,1,or_greater");

	// Texture sheet animation.
	ADD_GROUP("Texture Sheet Animation", "texture_sheet_");
	BIND_PROP(Variant::BOOL, texture_sheet_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, texture_sheet_tiles_x, PROPERTY_HINT_RANGE, "1,64,1,or_greater");
	BIND_PROP(Variant::INT, texture_sheet_tiles_y, PROPERTY_HINT_RANGE, "1,64,1,or_greater");
	BIND_PROP(Variant::INT, texture_sheet_mode, PROPERTY_HINT_ENUM, "Whole Sheet,Single Row");
	BIND_PROP(Variant::BOOL, texture_sheet_random_row, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, texture_sheet_row, PROPERTY_HINT_RANGE, "0,64,1,or_greater");
	BIND_PROP(Variant::INT, texture_sheet_time_mode, PROPERTY_HINT_ENUM, "Lifetime,FPS");
	BIND_PROP(Variant::OBJECT, texture_sheet_frame_over_time, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::FLOAT, texture_sheet_cycles, PROPERTY_HINT_RANGE, "0.01,100,0.01,or_greater");
	BIND_PROP(Variant::FLOAT, texture_sheet_fps, PROPERTY_HINT_RANGE, "0,120,0.1,or_greater");
	BIND_PROP(Variant::INT, texture_sheet_start_frame_min, PROPERTY_HINT_RANGE, "0,4096,1,or_greater");
	BIND_PROP(Variant::INT, texture_sheet_start_frame_max, PROPERTY_HINT_RANGE, "0,4096,1,or_greater");

	// Trails.
	ADD_GROUP("Trails", "trails_");
	BIND_PROP(Variant::BOOL, trails_enabled, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::INT, trails_mode, PROPERTY_HINT_ENUM, "Particles,Ribbon");
	BIND_PROP(Variant::INT, trails_ribbon_count, PROPERTY_HINT_RANGE, "1,64,1,or_greater");
	BIND_PROP(Variant::FLOAT, trails_ratio, PROPERTY_HINT_RANGE, "0,1,0.01");
	BIND_PROP(Variant::FLOAT, trails_lifetime, PROPERTY_HINT_RANGE, "0,1,0.01");
	BIND_PROP(Variant::FLOAT, trails_minimum_vertex_distance, PROPERTY_HINT_RANGE, "0,100,0.1,or_greater,suffix:px");
	BIND_PROP(Variant::INT, trails_max_points, PROPERTY_HINT_RANGE, "2,1000,1");
	BIND_PROP(Variant::BOOL, trails_die_with_particles, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::OBJECT, trails_texture, PROPERTY_HINT_RESOURCE_TYPE, "Texture2D");
	BIND_PROP(Variant::INT, trails_texture_mode, PROPERTY_HINT_ENUM, "Stretch,Tile");
	BIND_PROP(Variant::FLOAT, trails_tile_length, PROPERTY_HINT_RANGE, "1,1000,0.1,or_greater,suffix:px");
	BIND_PROP(Variant::BOOL, trails_size_affects_width, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::FLOAT, trails_width, PROPERTY_HINT_RANGE, "0,256,0.1,or_greater,suffix:px");
	BIND_PROP(Variant::OBJECT, trails_width_over_trail, PROPERTY_HINT_RESOURCE_TYPE, curve);
	BIND_PROP(Variant::BOOL, trails_inherit_particle_color, PROPERTY_HINT_NONE, "");
	BIND_PROP(Variant::OBJECT, trails_color_over_lifetime, PROPERTY_HINT_RESOURCE_TYPE, "Gradient");
	BIND_PROP(Variant::OBJECT, trails_color_over_trail, PROPERTY_HINT_RESOURCE_TYPE, "Gradient");

	// Renderer.
	ADD_GROUP("Renderer", "renderer_");
	BIND_PROP(Variant::OBJECT, renderer_texture, PROPERTY_HINT_RESOURCE_TYPE, "Texture2D");
	BIND_PROP(Variant::INT, renderer_alignment, PROPERTY_HINT_ENUM, "Rotation,Velocity");

	BIND_ENUM_CONSTANT(SPACE_LOCAL);
	BIND_ENUM_CONSTANT(SPACE_WORLD);
	BIND_ENUM_CONSTANT(SHAPE_POINT);
	BIND_ENUM_CONSTANT(SHAPE_CIRCLE);
	BIND_ENUM_CONSTANT(SHAPE_RECTANGLE);
	BIND_ENUM_CONSTANT(SHAPE_EDGE);
	BIND_ENUM_CONSTANT(DIRECTION_FIXED);
	BIND_ENUM_CONSTANT(DIRECTION_OUTWARD);
	BIND_ENUM_CONSTANT(DIRECTION_RANDOM);
	BIND_ENUM_CONSTANT(ALIGN_ROTATION);
	BIND_ENUM_CONSTANT(ALIGN_VELOCITY);
	BIND_ENUM_CONSTANT(TRAIL_TEXTURE_STRETCH);
	BIND_ENUM_CONSTANT(TRAIL_TEXTURE_TILE);
	BIND_ENUM_CONSTANT(COLLISION_PLANES);
	BIND_ENUM_CONSTANT(COLLISION_WORLD);
	BIND_ENUM_CONSTANT(QUALITY_HIGH);
	BIND_ENUM_CONSTANT(QUALITY_MEDIUM);
	BIND_ENUM_CONSTANT(QUALITY_LOW);
	BIND_ENUM_CONSTANT(SHEET_WHOLE);
	BIND_ENUM_CONSTANT(SHEET_SINGLE_ROW);
	BIND_ENUM_CONSTANT(SHEET_TIME_LIFETIME);
	BIND_ENUM_CONSTANT(SHEET_TIME_FPS);
	BIND_ENUM_CONSTANT(TRAIL_MODE_PARTICLES);
	BIND_ENUM_CONSTANT(TRAIL_MODE_RIBBON);
	BIND_ENUM_CONSTANT(TRIGGER_IGNORE);
	BIND_ENUM_CONSTANT(TRIGGER_KILL);
	BIND_ENUM_CONSTANT(TRIGGER_CALLBACK);
	BIND_ENUM_CONSTANT(TRIGGER_EVENT_INSIDE);
	BIND_ENUM_CONSTANT(TRIGGER_EVENT_OUTSIDE);
	BIND_ENUM_CONSTANT(TRIGGER_EVENT_ENTER);
	BIND_ENUM_CONSTANT(TRIGGER_EVENT_EXIT);
}
