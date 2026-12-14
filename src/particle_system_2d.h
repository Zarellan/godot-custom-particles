#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/curve.hpp>
#include <godot_cpp/classes/gradient.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters2d.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cstdint>
#include <vector>

#include "particle_burst_2d.h"
#include "sub_emitter_2d.h"

namespace godot {

// Declares a plain property: member + setter + getter.
#define PS_PROP(m_type, m_name, m_default)            \
	m_type m_name = m_default;                          \
                                                        \
public:                                                 \
	void set_##m_name(m_type p_v) { m_name = p_v; }     \
	m_type get_##m_name() const { return m_name; }      \
                                                        \
private:

// A CPU-simulated, Unity-style ("Shuriken") 2D particle system.
// Works on every renderer (Forward+, Mobile and Compatibility).
class ParticleSystem2D : public Node2D {
	GDCLASS(ParticleSystem2D, Node2D)

public:
	enum SimulationSpace {
		SPACE_LOCAL,
		SPACE_WORLD,
	};

	enum ShapeType {
		SHAPE_POINT,
		SHAPE_CIRCLE,
		SHAPE_RECTANGLE,
		SHAPE_EDGE,
	};

	enum DirectionMode {
		DIRECTION_FIXED, // shape_direction +/- shape_spread
		DIRECTION_OUTWARD, // away from the shape's center
		DIRECTION_RANDOM, // any direction
	};

	enum TrailTextureMode {
		TRAIL_TEXTURE_STRETCH, // texture stretched once along the whole trail
		TRAIL_TEXTURE_TILE, // texture repeats every trails_tile_length pixels
	};

	enum CollisionType {
		COLLISION_PLANES, // infinite lines defined by Node2Ds (cheap)
		COLLISION_WORLD, // raycasts against real physics bodies / TileMaps
	};

	enum CollisionQuality {
		QUALITY_HIGH, // every particle, every frame
		QUALITY_MEDIUM, // each particle every 2nd frame
		QUALITY_LOW, // each particle every 4th frame
	};

	enum SheetMode {
		SHEET_WHOLE, // play through every tile
		SHEET_SINGLE_ROW, // play one row only
	};

	enum SheetTimeMode {
		SHEET_TIME_LIFETIME, // frame follows the particle's lifetime (curve + cycles)
		SHEET_TIME_FPS, // fixed frames per second
	};

	enum TrailMode {
		TRAIL_MODE_PARTICLES, // every particle leaves its own trail
		TRAIL_MODE_RIBBON, // one ribbon connects the particles in spawn order
	};

	enum TriggerAction {
		TRIGGER_IGNORE,
		TRIGGER_KILL,
		TRIGGER_CALLBACK, // send the particle_triggered signal
	};

	enum TriggerEvent {
		TRIGGER_EVENT_INSIDE,
		TRIGGER_EVENT_OUTSIDE,
		TRIGGER_EVENT_ENTER,
		TRIGGER_EVENT_EXIT,
	};

	enum RenderAlignment {
		ALIGN_ROTATION, // use the particle's rotation
		ALIGN_VELOCITY, // face the direction of travel
	};

private:
	struct Particle {
		Vector2 pos;
		Vector2 vel;
		float age = 0.0f;
		float life = 1.0f;
		float size = 1.0f;
		float rot = 0.0f;
		Color color;
		Vector2 move_vel; // velocity actually used for movement last frame (for alignment)
		float r_vel = 0.0f; // per-particle randoms for "random between two constants"
		float r_shape = 0.0f;
		float r_force = 0.0f;
		float r_rot = 0.0f;
		int trail = -1; // index into `trails`, or -1 if this particle has no trail
		Vector2 check_pos; // where the last collision check ended
		float noise_size = 1.0f; // size multiplier from the Noise module
		float r_sheet = 0.0f; // random for start frame / random row
		uint64_t spawn_id = 0; // spawn order (used by ribbon trails)
		bool trig_inside = false; // inside a trigger zone last frame?
		bool trig_known = false; // trig_inside has been evaluated at least once
		ObjectID trig_zone; // zone the particle was last inside
	};

	struct PendingSub {
		int entry = 0;
		Vector2 position; // global
		Vector2 velocity; // global
		Color color;
	};

	struct PendingEvent {
		enum Kind {
			KIND_COLLISION,
			KIND_DEATH,
			KIND_TRIGGER,
		};
		Kind kind = KIND_DEATH;
		int trigger_event = 0;
		Vector2 position; // global
		Vector2 normal; // global
		Vector2 velocity; // global
		ObjectID collider;
	};

	struct TrailPoint {
		Vector2 pos;
		double time = 0.0; // sim_clock when recorded
	};

	struct Trail {
		int start = 0; // ring buffer: oldest point
		int count = 0;
		bool orphan = false; // particle died, trail is fading out on its own
		Color color; // last known color/width (used once orphaned)
		float width = 1.0f;
		float span = 1.0f; // how long a point stays, in seconds
		float particle_t = 0.0f;
	};

	// A Curve baked into a small table once per frame (fast to sample per particle).
	struct CurveLUT {
		float v[64];
		bool active = false;
		void bake(const Ref<Curve> &p_curve) {
			active = p_curve.is_valid();
			if (active) {
				for (int i = 0; i < 64; i++) {
					v[i] = (float)p_curve->sample_baked((float)i / 63.0f);
				}
			}
		}
		float at(float p_t) const {
			if (!active) {
				return 1.0f;
			}
			float f = p_t * 63.0f;
			int i0 = (int)f;
			if (i0 >= 63) {
				return v[63];
			}
			if (i0 < 0) {
				return v[0];
			}
			return v[i0] + (v[i0 + 1] - v[i0]) * (f - (float)i0);
		}
	};

	static constexpr int LUT_SIZE = 64;

	// ---- Main module ----
	double duration = 5.0;
	bool looping = true;
	bool prewarm = false;
	double start_delay_min = 0.0;
	double start_delay_max = 0.0;
	double start_lifetime_min = 2.0;
	double start_lifetime_max = 2.0;
	double start_speed_min = 100.0;
	double start_speed_max = 100.0;
	double start_size_min = 16.0;
	double start_size_max = 16.0;
	double start_rotation_min = 0.0; // degrees
	double start_rotation_max = 0.0; // degrees
	Color start_color = Color(1, 1, 1, 1);
	Ref<Gradient> start_color_random; // optional: pick a random color from this gradient
	double gravity_modifier = 0.0;
	SimulationSpace simulation_space = SPACE_LOCAL;
	double simulation_speed = 1.0;
	bool play_on_awake = true;
	int max_particles = 1000;
	bool editor_always_simulate = false; // simulate in the editor even when not selected
	bool editor_selected = false; // set by the editor plugin
	double editor_speed = 1.0; // editor toolbar playback speed
	bool auto_random_seed = true;
	int64_t random_seed = 0;

	// ---- Emission module ----
	bool emission_enabled = true;
	double emission_rate_over_time = 10.0;
	double emission_rate_over_distance = 0.0;
	TypedArray<ParticleBurst2D> emission_bursts;

	// ---- Shape module ----
	bool shape_enabled = true;
	ShapeType shape_type = SHAPE_POINT;
	double shape_radius = 25.0;
	double shape_radius_thickness = 1.0; // 0 = edge only, 1 = whole area
	double shape_arc = 360.0; // degrees
	Vector2 shape_size = Vector2(50, 50);
	double shape_length = 100.0;
	Vector2 shape_offset;
	double shape_rotation = 0.0; // degrees
	DirectionMode shape_direction_mode = DIRECTION_FIXED;
	double shape_direction = -90.0; // degrees, -90 = up
	double shape_spread = 0.0; // degrees, +/- around shape_direction
	bool shape_show_gizmo = true;

	// ---- Velocity over Lifetime ----
	PS_PROP(bool, velocity_over_lifetime_enabled, false)
	PS_PROP(Vector2, velocity_over_lifetime_linear_min, Vector2())
	PS_PROP(Vector2, velocity_over_lifetime_linear_max, Vector2())
	PS_PROP(Ref<Curve>, velocity_over_lifetime_linear_curve_x, Ref<Curve>())
	PS_PROP(Ref<Curve>, velocity_over_lifetime_linear_curve_y, Ref<Curve>())
	PS_PROP(SimulationSpace, velocity_over_lifetime_space, SPACE_LOCAL)
	PS_PROP(double, velocity_over_lifetime_orbital_min, 0.0)
	PS_PROP(double, velocity_over_lifetime_orbital_max, 0.0)
	PS_PROP(Ref<Curve>, velocity_over_lifetime_orbital_curve, Ref<Curve>())
	PS_PROP(double, velocity_over_lifetime_radial_min, 0.0)
	PS_PROP(double, velocity_over_lifetime_radial_max, 0.0)
	PS_PROP(Ref<Curve>, velocity_over_lifetime_radial_curve, Ref<Curve>())
	PS_PROP(Vector2, velocity_over_lifetime_offset, Vector2())
	PS_PROP(double, velocity_over_lifetime_speed_modifier, 1.0)
	PS_PROP(Ref<Curve>, velocity_over_lifetime_speed_modifier_curve, Ref<Curve>())

	// ---- Limit Velocity over Lifetime ----
	PS_PROP(bool, limit_velocity_over_lifetime_enabled, false)
	PS_PROP(double, limit_velocity_over_lifetime_speed, 200.0)
	PS_PROP(Ref<Curve>, limit_velocity_over_lifetime_speed_curve, Ref<Curve>())
	PS_PROP(double, limit_velocity_over_lifetime_dampen, 1.0)
	PS_PROP(double, limit_velocity_over_lifetime_drag, 0.0)
	PS_PROP(Ref<Curve>, limit_velocity_over_lifetime_drag_curve, Ref<Curve>())
	PS_PROP(bool, limit_velocity_over_lifetime_multiply_drag_by_velocity, false)

	// ---- Inherit Velocity ----
	PS_PROP(bool, inherit_velocity_enabled, false)
	PS_PROP(double, inherit_velocity_multiplier, 1.0)

	// ---- Force over Lifetime ----
	PS_PROP(bool, force_over_lifetime_enabled, false)
	PS_PROP(Vector2, force_over_lifetime_min, Vector2())
	PS_PROP(Vector2, force_over_lifetime_max, Vector2())
	PS_PROP(Ref<Curve>, force_over_lifetime_curve_x, Ref<Curve>())
	PS_PROP(Ref<Curve>, force_over_lifetime_curve_y, Ref<Curve>())
	PS_PROP(SimulationSpace, force_over_lifetime_space, SPACE_LOCAL)

	// ---- Rotation over Lifetime ----
	PS_PROP(bool, rotation_over_lifetime_enabled, false)
	PS_PROP(double, rotation_over_lifetime_angular_velocity_min, 45.0)
	PS_PROP(double, rotation_over_lifetime_angular_velocity_max, 45.0)
	PS_PROP(Ref<Curve>, rotation_over_lifetime_curve, Ref<Curve>())

	// ---- Trails ----
	bool trails_enabled = false;
	int trails_max_points = 40;
	PS_PROP(double, trails_ratio, 1.0)
	PS_PROP(double, trails_lifetime, 0.3)
	PS_PROP(double, trails_minimum_vertex_distance, 4.0)
	PS_PROP(bool, trails_die_with_particles, true)
	PS_PROP(Ref<Texture2D>, trails_texture, Ref<Texture2D>())
	PS_PROP(TrailTextureMode, trails_texture_mode, TRAIL_TEXTURE_STRETCH)
	PS_PROP(double, trails_tile_length, 32.0)
	PS_PROP(double, trails_width, 8.0)
	PS_PROP(Ref<Curve>, trails_width_over_trail, Ref<Curve>())
	PS_PROP(bool, trails_inherit_particle_color, true)
	PS_PROP(Ref<Gradient>, trails_color_over_lifetime, Ref<Gradient>())
	PS_PROP(Ref<Gradient>, trails_color_over_trail, Ref<Gradient>())
	PS_PROP(int, trails_ribbon_count, 1)
	TrailMode trails_mode = TRAIL_MODE_PARTICLES;

	bool trails_size_affects_width = true;

	// ---- Collision ----
	PS_PROP(bool, collision_enabled, false)
	PS_PROP(TypedArray<NodePath>, collision_planes, TypedArray<NodePath>())
	PS_PROP(uint32_t, collision_mask, 1)
	PS_PROP(bool, collision_collide_with_bodies, true)
	PS_PROP(bool, collision_collide_with_areas, false)
	PS_PROP(CollisionQuality, collision_quality, QUALITY_HIGH)
	PS_PROP(double, collision_dampen, 0.0)
	PS_PROP(double, collision_bounce, 0.6)
	PS_PROP(double, collision_lifetime_loss, 0.0)
	PS_PROP(double, collision_min_kill_speed, 0.0)
	PS_PROP(double, collision_max_kill_speed, 100000.0)
	PS_PROP(double, collision_radius_scale, 1.0)
	CollisionType collision_type = COLLISION_WORLD;

	// ---- Events ----
	PS_PROP(bool, events_send_collision, false)
	PS_PROP(bool, events_send_death, false)
	PS_PROP(int, events_max_per_frame, 64)

	// ---- Noise ----
	PS_PROP(bool, noise_enabled, false)
	PS_PROP(double, noise_strength, 60.0)
	PS_PROP(Ref<Curve>, noise_strength_curve, Ref<Curve>())
	PS_PROP(double, noise_frequency, 0.01)
	PS_PROP(double, noise_scroll_speed, 0.5)
	PS_PROP(int, noise_octaves, 1)
	PS_PROP(double, noise_octave_multiplier, 0.5)
	PS_PROP(double, noise_octave_scale, 2.0)
	PS_PROP(double, noise_position_amount, 1.0)
	PS_PROP(double, noise_rotation_amount, 0.0)
	PS_PROP(double, noise_size_amount, 0.0)

	// ---- Sub Emitters ----
	PS_PROP(TypedArray<SubEmitter2D>, sub_emitters, TypedArray<SubEmitter2D>())
	PS_PROP(int, sub_emitters_max_per_frame, 256)

	// ---- Texture Sheet Animation ----
	PS_PROP(bool, texture_sheet_enabled, false)
	PS_PROP(int, texture_sheet_tiles_x, 1)
	PS_PROP(int, texture_sheet_tiles_y, 1)
	PS_PROP(SheetMode, texture_sheet_mode, SHEET_WHOLE)
	PS_PROP(int, texture_sheet_row, 0)
	PS_PROP(bool, texture_sheet_random_row, false)
	PS_PROP(SheetTimeMode, texture_sheet_time_mode, SHEET_TIME_LIFETIME)
	PS_PROP(Ref<Curve>, texture_sheet_frame_over_time, Ref<Curve>())
	PS_PROP(double, texture_sheet_fps, 12.0)
	PS_PROP(int, texture_sheet_start_frame_min, 0)
	PS_PROP(int, texture_sheet_start_frame_max, 0)
	PS_PROP(double, texture_sheet_cycles, 1.0)

	// ---- Triggers ----
	PS_PROP(bool, triggers_enabled, false)
	PS_PROP(TypedArray<NodePath>, triggers_zones, TypedArray<NodePath>())
	PS_PROP(TriggerAction, triggers_inside, TRIGGER_KILL)
	PS_PROP(TriggerAction, triggers_outside, TRIGGER_IGNORE)
	PS_PROP(TriggerAction, triggers_enter, TRIGGER_IGNORE)
	PS_PROP(TriggerAction, triggers_exit, TRIGGER_IGNORE)
	PS_PROP(double, triggers_radius_scale, 1.0)

	// ---- Over-lifetime modules ----
	bool color_over_lifetime_enabled = false;
	Ref<Gradient> color_over_lifetime_gradient;
	bool size_over_lifetime_enabled = false;
	Ref<Curve> size_over_lifetime_curve;

	// ---- Renderer module ----
	Ref<Texture2D> renderer_texture;
	RenderAlignment renderer_alignment = ALIGN_ROTATION;

	// ---- Runtime state ----
	std::vector<Particle> particles;
	std::vector<int> burst_cycles_done;
	bool playing = false;
	bool paused = false;
	bool emitting = false;
	double system_time = 0.0;
	double delay_remaining = 0.0;
	double emit_accum = 0.0;
	double distance_accum = 0.0;
	Vector2 last_global_pos;
	bool has_last_pos = false;
	uint64_t rng_state = 0x9E3779B97F4A7C15ULL;

	Vector2 emitter_velocity; // world-space, for Inherit Velocity

	CurveLUT size_lut;
	Color color_lut[LUT_SIZE];
	CurveLUT lut_vel_x, lut_vel_y, lut_orbital, lut_radial, lut_speed_mod;
	CurveLUT lut_limit, lut_drag;
	CurveLUT lut_force_x, lut_force_y;
	CurveLUT lut_rot;

	Ref<MultiMesh> multimesh;
	Ref<ArrayMesh> quad_mesh;
	PackedFloat32Array buffer;
	int mm_capacity = 0; // MultiMesh instance count; grows/shrinks with the live particle count

	// Collision / events
	Ref<PhysicsRayQueryParameters2D> ray_query;
	uint32_t collision_frame = 0;
	std::vector<PendingEvent> pending_events;

	// Sub emitters / texture sheet
	std::vector<PendingSub> pending_subs;
	CurveLUT lut_noise, lut_sheet;
	Ref<ArrayMesh> particle_mesh; // used instead of the MultiMesh when Texture Sheet Animation is on
	bool particle_mesh_has_data = false;
	PackedVector2Array pm_verts;
	PackedVector2Array pm_uvs;
	PackedColorArray pm_colors;
	PackedInt32Array pm_indices;

	uint64_t next_spawn_id = 0;

	// Trails
	double sim_clock = 0.0;
	std::vector<Trail> trails;
	std::vector<TrailPoint> trail_points; // trails.size() * trails_max_points
	std::vector<int> trail_free;
	std::vector<int> trail_orphans;
	CurveLUT lut_trail_width;
	Color trail_life_lut[LUT_SIZE];
	Color trail_along_lut[LUT_SIZE];
	Ref<ArrayMesh> trail_mesh;
	bool trail_mesh_has_data = false;
	PackedVector2Array trail_verts;
	PackedVector2Array trail_uvs;
	PackedColorArray trail_colors;
	PackedInt32Array trail_indices;

	// Internal helpers.
	uint64_t _rand_u64();
	float _randf();
	float _rand_range(double p_min, double p_max);
	void _reseed();
	bool _is_simulating_here() const;
	void _ensure_render_resources();
	void _update_luts();
	void _handle_death(Particle &p_p, const Transform2D &p_gxf);
	void _flush_events();
	void _queue_sub(SubEmitter2D::Trigger p_trigger, const Particle &p_p, const Transform2D &p_gxf);
	void _flush_subs();
	void _build_sheet_mesh(const Transform2D &p_to_local, bool p_convert, int p_count, float p_sx, float p_sy);
	static float _noise3(float p_x, float p_y, float p_z);
	float _fbm(float p_x, float p_y, float p_z) const;
	Color _particle_color(const Particle &p_p, float p_t) const;
	float _particle_size(const Particle &p_p, float p_t) const;
	int _trail_alloc();
	void _trail_release(int p_id);
	void _trail_push(int p_id, const Vector2 &p_pos);
	void _trail_expire(int p_id);
	void _clear_trails();
	void _build_trail_mesh(const Transform2D &p_to_local, bool p_convert);
	static Color _sample_color_lut(const Color *p_lut, float p_t);
	void _bake_sim_luts();
	void _reset_bursts();
	void _spawn(int p_count, const Vector2 &p_prev_origin, const Vector2 &p_cur_origin, bool p_even);
	void _spawn_one(const Transform2D &p_emit_xform);
	void _advance_emission(double p_dt, const Vector2 &p_prev_origin, const Vector2 &p_cur_origin);
	void _simulate(double p_dt, bool p_render);
	void _update_render();
	void _draw_gizmo();

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &p_property) const;

public:
	ParticleSystem2D();
	~ParticleSystem2D();

	// Playback (same idea as Unity's ParticleSystem API).
	void play();
	void stop(bool p_clear = false);
	void pause();
	void clear();
	void restart();
	void emit(int p_count);
	void emit_at(const Vector2 &p_global_position, int p_count, const Vector2 &p_velocity = Vector2(), const Color &p_color = Color(1, 1, 1, 1));
	void simulate(double p_time);
	bool is_playing() const { return playing; }
	bool is_paused() const { return paused; }
	bool is_emitting() const { return playing && emitting && !paused; }
	int get_particle_count() const { return (int)particles.size(); }
	double get_time() const { return system_time; }

	// Main
	void set_duration(double p_v);
	double get_duration() const { return duration; }
	void set_looping(bool p_v) { looping = p_v; }
	bool get_looping() const { return looping; }
	void set_prewarm(bool p_v) { prewarm = p_v; }
	bool get_prewarm() const { return prewarm; }
	void set_start_delay_min(double p_v) { start_delay_min = MAX(0.0, p_v); }
	double get_start_delay_min() const { return start_delay_min; }
	void set_start_delay_max(double p_v) { start_delay_max = MAX(0.0, p_v); }
	double get_start_delay_max() const { return start_delay_max; }
	void set_start_lifetime_min(double p_v) { start_lifetime_min = MAX(0.001, p_v); }
	double get_start_lifetime_min() const { return start_lifetime_min; }
	void set_start_lifetime_max(double p_v) { start_lifetime_max = MAX(0.001, p_v); }
	double get_start_lifetime_max() const { return start_lifetime_max; }
	void set_start_speed_min(double p_v) { start_speed_min = p_v; }
	double get_start_speed_min() const { return start_speed_min; }
	void set_start_speed_max(double p_v) { start_speed_max = p_v; }
	double get_start_speed_max() const { return start_speed_max; }
	void set_start_size_min(double p_v) { start_size_min = MAX(0.0, p_v); }
	double get_start_size_min() const { return start_size_min; }
	void set_start_size_max(double p_v) { start_size_max = MAX(0.0, p_v); }
	double get_start_size_max() const { return start_size_max; }
	void set_start_rotation_min(double p_v) { start_rotation_min = p_v; }
	double get_start_rotation_min() const { return start_rotation_min; }
	void set_start_rotation_max(double p_v) { start_rotation_max = p_v; }
	double get_start_rotation_max() const { return start_rotation_max; }
	void set_start_color(const Color &p_v) { start_color = p_v; }
	Color get_start_color() const { return start_color; }
	void set_start_color_random(const Ref<Gradient> &p_v) { start_color_random = p_v; }
	Ref<Gradient> get_start_color_random() const { return start_color_random; }
	void set_gravity_modifier(double p_v) { gravity_modifier = p_v; }
	double get_gravity_modifier() const { return gravity_modifier; }
	void set_simulation_space(SimulationSpace p_v);
	SimulationSpace get_simulation_space() const { return simulation_space; }
	void set_simulation_speed(double p_v) { simulation_speed = MAX(0.0, p_v); }
	double get_simulation_speed() const { return simulation_speed; }
	void set_play_on_awake(bool p_v) { play_on_awake = p_v; }
	bool get_play_on_awake() const { return play_on_awake; }
	void set_max_particles(int p_v);
	int get_max_particles() const { return max_particles; }
	void set_editor_always_simulate(bool p_v);
	bool get_editor_always_simulate() const { return editor_always_simulate; }

	// Used by the editor toolbar plugin (not exposed to scripts).
	void editor_set_selected(bool p_selected, bool p_play = true);
	bool editor_is_selected() const { return editor_selected; }
	void editor_set_speed(double p_speed) { editor_speed = MAX(0.0, p_speed); }
	void set_auto_random_seed(bool p_v);
	bool get_auto_random_seed() const { return auto_random_seed; }
	void set_random_seed(int64_t p_v);
	int64_t get_random_seed() const { return random_seed; }

	// Emission
	void set_emission_enabled(bool p_v) { emission_enabled = p_v; }
	bool get_emission_enabled() const { return emission_enabled; }
	void set_emission_rate_over_time(double p_v) { emission_rate_over_time = MAX(0.0, p_v); }
	double get_emission_rate_over_time() const { return emission_rate_over_time; }
	void set_emission_rate_over_distance(double p_v) { emission_rate_over_distance = MAX(0.0, p_v); }
	double get_emission_rate_over_distance() const { return emission_rate_over_distance; }
	void set_emission_bursts(const TypedArray<ParticleBurst2D> &p_v);
	TypedArray<ParticleBurst2D> get_emission_bursts() const { return emission_bursts; }

	// Shape
	void set_shape_enabled(bool p_v);
	bool get_shape_enabled() const { return shape_enabled; }
	void set_shape_type(ShapeType p_v);
	ShapeType get_shape_type() const { return shape_type; }
	void set_shape_radius(double p_v);
	double get_shape_radius() const { return shape_radius; }
	void set_shape_radius_thickness(double p_v);
	double get_shape_radius_thickness() const { return shape_radius_thickness; }
	void set_shape_arc(double p_v);
	double get_shape_arc() const { return shape_arc; }
	void set_shape_size(const Vector2 &p_v);
	Vector2 get_shape_size() const { return shape_size; }
	void set_shape_length(double p_v);
	double get_shape_length() const { return shape_length; }
	void set_shape_offset(const Vector2 &p_v);
	Vector2 get_shape_offset() const { return shape_offset; }
	void set_shape_rotation(double p_v);
	double get_shape_rotation() const { return shape_rotation; }
	void set_shape_direction_mode(DirectionMode p_v);
	DirectionMode get_shape_direction_mode() const { return shape_direction_mode; }
	void set_shape_direction(double p_v);
	double get_shape_direction() const { return shape_direction; }
	void set_shape_spread(double p_v);
	double get_shape_spread() const { return shape_spread; }
	void set_shape_show_gizmo(bool p_v);
	bool get_shape_show_gizmo() const { return shape_show_gizmo; }

	// Over lifetime
	void set_color_over_lifetime_enabled(bool p_v) { color_over_lifetime_enabled = p_v; }
	bool get_color_over_lifetime_enabled() const { return color_over_lifetime_enabled; }
	void set_color_over_lifetime_gradient(const Ref<Gradient> &p_v) { color_over_lifetime_gradient = p_v; }
	Ref<Gradient> get_color_over_lifetime_gradient() const { return color_over_lifetime_gradient; }
	void set_size_over_lifetime_enabled(bool p_v) { size_over_lifetime_enabled = p_v; }
	bool get_size_over_lifetime_enabled() const { return size_over_lifetime_enabled; }
	void set_size_over_lifetime_curve(const Ref<Curve> &p_v) { size_over_lifetime_curve = p_v; }
	Ref<Curve> get_size_over_lifetime_curve() const { return size_over_lifetime_curve; }

	// Collision
	void set_collision_type(CollisionType p_v);
	CollisionType get_collision_type() const { return collision_type; }

	// Trails
	void set_trails_enabled(bool p_v);
	bool get_trails_enabled() const { return trails_enabled; }
	void set_trails_max_points(int p_v);
	int get_trails_max_points() const { return trails_max_points; }
	void set_trails_size_affects_width(bool p_v);
	void set_trails_mode(TrailMode p_v);
	TrailMode get_trails_mode() const { return trails_mode; }
	bool get_trails_size_affects_width() const { return trails_size_affects_width; }

	// Renderer
	void set_renderer_texture(const Ref<Texture2D> &p_v);
	Ref<Texture2D> get_renderer_texture() const { return renderer_texture; }
	void set_renderer_alignment(RenderAlignment p_v) { renderer_alignment = p_v; }
	RenderAlignment get_renderer_alignment() const { return renderer_alignment; }
};

} // namespace godot

VARIANT_ENUM_CAST(ParticleSystem2D::SimulationSpace);
VARIANT_ENUM_CAST(ParticleSystem2D::ShapeType);
VARIANT_ENUM_CAST(ParticleSystem2D::DirectionMode);
VARIANT_ENUM_CAST(ParticleSystem2D::RenderAlignment);
VARIANT_ENUM_CAST(ParticleSystem2D::TrailTextureMode);
VARIANT_ENUM_CAST(ParticleSystem2D::CollisionType);
VARIANT_ENUM_CAST(ParticleSystem2D::CollisionQuality);
VARIANT_ENUM_CAST(ParticleSystem2D::SheetMode);
VARIANT_ENUM_CAST(ParticleSystem2D::SheetTimeMode);
VARIANT_ENUM_CAST(ParticleSystem2D::TrailMode);
VARIANT_ENUM_CAST(ParticleSystem2D::TriggerAction);
VARIANT_ENUM_CAST(ParticleSystem2D::TriggerEvent);
