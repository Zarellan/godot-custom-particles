# Custom Particles: a Unity-style 2D particle system for Godot 4.8 (GDExtension, C++)

"Min/Max + curve" works like Unity's modes: each particle picks a random
value between Min and Max (set them equal for a constant), then the
optional Curve multiplies it over the particle's lifetime.

A CPU-simulated particle system modeled on Unity's Particle System, built
for 2D. Everything is drawn with one MultiMesh, so it runs the same on
**Forward+, Mobile and Compatibility**.

## Folder layout

```
C:\GodotParticleSystem\
├─ particle-system-unity\              Godot project (demo + testing)
│   ├─ addons\custom_particles\
│   │   ├─ custom_particles.gdextension
│   │   └─ bin\                        compiled libraries land here
│   └─ demo\demo.tscn                  example effects
└─ extension\                          C++ source (this folder)
    ├─ godot-cpp\                      official C++ bindings (10.0.1)
    ├─ src\
    ├─ SConstruct
    └─ .github\workflows\build.yml     builds every platform on GitHub
```

## Building on Windows

Open a terminal in this `extension` folder and run:

```
scons                              # debug build (used by the editor)
scons target=template_release      # release build (used by release exports)
```

The first build compiles godot-cpp and takes a while; later builds only
recompile your own files. The `.dll` files are written straight into
`particle-system-unity\addons\custom_particles\bin\`.

`reloadable = true` is set, so you can rebuild while the editor is open.

Other platforms: `scons platform=linux`, `platform=android arch=arm64`,
`platform=web`, `platform=macos` (Mac only). Or push this folder to GitHub
and let `.github/workflows/build.yml` build all of them.

## Using it in another project

Copy `addons/custom_particles/` into the project. That's all.

## Modules

| Unity module | Here |
| --- | --- |
| Main | duration, looping, prewarm, start delay / lifetime / speed / size / rotation (random between two constants), start color (+ random from gradient), gravity modifier, simulation space (Local / World), simulation speed, play on awake, max particles, random seed |
| Emission | rate over time, rate over distance, bursts (`ParticleBurst2D`: time, count min/max, cycles, interval, probability) |
| Shape | Point, Circle (radius, thickness, arc), Rectangle, Edge; offset, rotation; direction Fixed / Outward / Random with spread; editor gizmo |
| Velocity over Lifetime | linear (min/max + X/Y curves, Local/World), orbital (°/s), radial, center offset, speed modifier |
| Limit Velocity over Lifetime | speed limit (+ curve), dampen, drag (+ curve, optional multiply by velocity) |
| Inherit Velocity | multiplier (World space; uses the emitter's movement when each particle spawns) |
| Force over Lifetime | min/max force + X/Y curves, Local/World |
| Color over Lifetime | Gradient |
| Size over Lifetime | Curve |
| Rotation over Lifetime | angular velocity min/max (°/s) + curve |
| Noise | smooth scrolling Perlin noise: strength (+ curve), frequency, scroll speed, octaves (multiplier/scale), position / rotation / size amounts |
| Collision | **Planes**: Node2Ds used as infinite lines (normal = the node's up), drawn in the editor. **World**: raycasts against real physics bodies and TileMaps (collision mask, bodies/areas, quality High/Medium/Low). Dampen, bounce, lifetime loss, min/max kill speed, radius scale |
| Triggers | zones = any Node2D (e.g. Area2D) with CollisionShape2D (circle, rectangle, capsule, convex polygon) or CollisionPolygon2D children. Inside / Outside / Enter / Exit actions: Ignore, Kill or Callback (`particle_triggered` signal). Radius scale |
| Events | signals `particle_collided(position, normal, velocity, collider)` and `particle_died(position, velocity)`, global coordinates, capped per frame |
| Sub Emitters | list of `SubEmitter2D`: target emitter, trigger (Birth / Collision / Death), count min/max, probability, inherit color, inherit velocity |
| Texture Sheet Animation | tiles X/Y, Whole Sheet or Single Row (fixed or random row), Lifetime mode (frame-over-time curve + cycles) or FPS mode, random start frame. No special material needed; custom shaders still get normal UV/COLOR |
| Trails | mode **Particles** (one trail per particle) or **Ribbon** (connects particles in spawn order, with ribbon count). Particles mode: ratio, lifetime (fraction of particle life), minimum vertex distance, max points, die with particles, texture (Stretch / Tile), width from particle size or fixed, width over trail, inherit particle color, color over lifetime, color over trail. All trails are one mesh = one draw call, drawn behind the particles |
| Renderer | texture (aspect kept), alignment Rotation / Velocity. Blend modes: set a `CanvasItemMaterial` on the node's Material |

## Editor preview (like Unity's "Particle Effect" panel)

Select a `ParticleSystem2D` in the 2D editor and it starts playing, together
with its child particle systems and its sub-emitter targets. The 2D toolbar
shows **Play/Pause**, **Restart**, **Stop**, an editor-only **Speed**, the
current **Time** and the **Particles** count. Deselect it and it stops and
clears. The shape gizmo is only drawn for the selected system.
Turn on **Editor Always Simulate** on a node to keep it playing in the editor
even when it isn't selected. This loads with the extension; there's no plugin
to enable.

## Script API

```gdscript
$ParticleSystem2D.play()
$ParticleSystem2D.stop()          # stop emitting, let particles die
$ParticleSystem2D.stop(true)      # stop and clear
$ParticleSystem2D.pause()
$ParticleSystem2D.restart()
$ParticleSystem2D.emit(20)        # instant extra particles
$ParticleSystem2D.emit_at(global_pos, 10, velocity, color)  # spawn somewhere else
$ParticleSystem2D.simulate(1.5)   # fast-forward
$ParticleSystem2D.finished.connect(_on_done)
$ParticleSystem2D.particle_collided.connect(_on_hit)   # needs Events > Send Collision
$ParticleSystem2D.particle_died.connect(_on_died)      # needs Events > Send Death
$ParticleSystem2D.particle_triggered.connect(_on_trig) # a Triggers action set to Callback
# _on_trig(event, position, velocity, zone): event is ParticleSystem2D.TRIGGER_EVENT_INSIDE / OUTSIDE / ENTER / EXIT
```

## Roadmap

- Android / Web / Mac builds (use `ci/build.yml` on GitHub)
