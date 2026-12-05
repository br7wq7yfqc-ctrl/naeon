extends Node3D
## NAEON hero asset viewer: sci-fi showroom with five turntable plinths.
## Heavy assets are NOT in git: GLBs and PBR textures live in res://local/heroes/ (gitignored).
## Missing GLB -> placeholder capsule with the hero name. See docs/design/HERO_VIEWER.md.
## Controls: 1-5 / Left-Right = hero, LMB/RMB drag = orbit, wheel = zoom, Space = pause turntable, L = LOD0/LOD1,
## A = cycle animation (idle/walk/run) for rigged heroes (GLB with an AnimationPlayer, e.g. Egida v2).
## F = shell fur on/off (surfaces with a vertex-colour fur mask, written by pipeline/scripts/hero_fur_mask.py).
## Screenshot mode: godot --path godot res://scenes/tools/hero_viewer.tscn -- --shots=<abs_dir>

const HERO_DIR := "res://local/heroes/"
const TEX_DIR := "res://local/heroes/tex/"
const HEROES := [
	{"id": "egida", "name": "Эгида", "role": "белый полярный волк", "h": 1.85, "eye": [0.908, 0.06]},
	{"id": "medoed", "name": "Медоед", "role": "медоед, энергокристалл", "h": 1.50, "eye": [0.895, 0.09]},
	{"id": "felix", "name": "Феликс", "role": "снежный барс, два клинка", "h": 1.83, "eye": [0.895, 0.12]},
	{"id": "avian", "name": "Авиан", "role": "ястреб, клинок", "h": 1.90, "eye": [0.923, 0.16]},
	{"id": "ursus", "name": "Урсус", "role": "полярный медведь, когти", "h": 2.25, "eye": [0.918, 0.19]},
]
const SPACING := 3.6
const CYAN := Color(0.2, 0.85, 1.0)
const FUR_SHADER := preload("res://shaders/hero_fur_shell.gdshader")
const FUR_SHELLS := 14

var _cur := 0
var _lod := 0
var _spin := true
var _yaw := 0.0
var _pitch := -0.12
var _dist := 4.6
var _focus := Vector3.ZERO
var _focus_target := Vector3.ZERO
var _turntables: Array[Node3D] = []
var _models: Array[Node3D] = []
var _cam: Camera3D
var _spot: SpotLight3D
var _label: Label
var _shots_dir := ""
const ANIM_CYCLE := ["idle", "walk", "run"]
var _anim_players: Array = []
var _anim_idx: Array[int] = []
var _fur := false

func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--shots="):
			_shots_dir = a.substr(8)
	_build_environment()
	_build_room()
	_build_plinths()
	_build_camera_and_ui()
	_select(0, true)
	if _shots_dir != "":
		_spin = false
		_take_shots.call_deferred()

# ---------- materials ----------
func _load_tex(path: String) -> Texture2D:
	if ResourceLoader.exists(path):
		var r = load(path)
		if r is Texture2D:
			return r
	var img := Image.load_from_file(ProjectSettings.globalize_path(path))
	if img == null or img.is_empty():
		return null
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _pbr(set_name: String, uv_scale: float, tint := Color.WHITE, metal := 1.0) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = tint
	var base := TEX_DIR + set_name + "/"
	var c := _load_tex(base + "Color.jpg")
	if c == null:
		m.albedo_color = Color(0.25, 0.27, 0.3) * tint
		m.metallic = 0.6
		m.roughness = 0.45
		return m
	m.albedo_texture = c
	var n := _load_tex(base + "NormalGL.jpg")
	if n:
		m.normal_enabled = true
		m.normal_texture = n
	var r := _load_tex(base + "Roughness.jpg")
	if r:
		m.roughness_texture = r
		m.roughness = 1.0
	var mt := _load_tex(base + "Metalness.jpg")
	if mt:
		m.metallic_texture = mt
		m.metallic = metal
	m.uv1_triplanar = true
	m.uv1_world_triplanar = true
	m.uv1_scale = Vector3.ONE * uv_scale
	return m

func _emissive(col: Color, energy: float) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = col * 0.2
	m.emission_enabled = true
	m.emission = col
	m.emission_energy_multiplier = energy
	return m

func _box(size: Vector3, pos: Vector3, mat: Material, parent: Node = self) -> MeshInstance3D:
	var mi := MeshInstance3D.new()
	var bm := BoxMesh.new()
	bm.size = size
	mi.mesh = bm
	mi.material_override = mat
	mi.position = pos
	parent.add_child(mi)
	return mi

# ---------- scene ----------
func _build_environment() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.015, 0.02, 0.03)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.35, 0.42, 0.5)
	env.ambient_light_energy = 0.9
	env.reflected_light_source = Environment.REFLECTION_SOURCE_BG
	env.tonemap_mode = Environment.TONE_MAPPER_ACES
	env.tonemap_exposure = 1.0
	env.tonemap_white = 6.0
	env.glow_enabled = true
	env.glow_intensity = 0.6
	env.glow_bloom = 0.05
	env.glow_hdr_threshold = 1.2
	env.ssao_enabled = true
	env.ssao_radius = 1.2
	env.ssao_intensity = 2.0
	env.ssr_enabled = true
	env.ssil_enabled = false
	env.fog_enabled = true
	env.fog_light_color = Color(0.05, 0.08, 0.12)
	env.fog_density = 0.008
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var key := DirectionalLight3D.new()
	key.rotation_degrees = Vector3(-50, -35, 0)
	key.light_energy = 1.6
	key.light_color = Color(1.0, 0.96, 0.9)
	key.shadow_enabled = true
	add_child(key)
	var fill := OmniLight3D.new()
	fill.position = Vector3(-6, 4.5, 8)
	fill.omni_range = 18
	fill.light_energy = 2.0
	fill.light_color = Color(0.6, 0.75, 1.0)
	add_child(fill)
	var rim := OmniLight3D.new()
	rim.position = Vector3(0, 4.5, -5)
	rim.omni_range = 16
	rim.light_energy = 2.5
	rim.light_color = CYAN
	add_child(rim)
	for i in 5:
		var o := OmniLight3D.new()
		o.position = Vector3((i - 2) * SPACING, 4.2, 1.5)
		o.omni_range = 6.0
		o.light_energy = 1.2
		o.light_color = Color(0.85, 0.92, 1.0)
		add_child(o)
	_spot = SpotLight3D.new()
	_spot.spot_range = 12
	_spot.spot_angle = 22
	_spot.light_energy = 6.0
	_spot.shadow_enabled = true
	add_child(_spot)

	var probe := ReflectionProbe.new()
	probe.size = Vector3(30, 9, 22)
	probe.position = Vector3(0, 3, 4)
	probe.update_mode = ReflectionProbe.UPDATE_ONCE
	probe.box_projection = true
	add_child(probe)

func _build_room() -> void:
	var w := 30.0
	var d := 22.0
	var h := 8.0
	var zc := 4.0  # room centre: back wall at z=-7, front wall at z=+15
	var floor_mat := _pbr("MetalPlates006", 0.5, Color(0.8, 0.85, 0.9))
	var wall_mat := _pbr("MetalPlates001", 0.35, Color(0.55, 0.6, 0.68))
	var ceil_mat := _pbr("Metal049A", 0.25, Color(0.5, 0.5, 0.55))
	var trim_mat := _pbr("Metal032", 0.6, Color(0.55, 0.6, 0.66))
	_box(Vector3(w, 0.2, d), Vector3(0, -0.1, zc), floor_mat)
	_box(Vector3(w, 0.2, d), Vector3(0, h, zc), ceil_mat)
	_box(Vector3(w, h, 0.3), Vector3(0, h / 2, zc - d / 2), wall_mat)
	_box(Vector3(w, h, 0.3), Vector3(0, h / 2, zc + d / 2), wall_mat)
	_box(Vector3(0.3, h, d), Vector3(-w / 2, h / 2, zc), wall_mat)
	_box(Vector3(0.3, h, d), Vector3(w / 2, h / 2, zc), wall_mat)
	var strip := _emissive(CYAN, 4.0)
	# pillars with light strips along back wall
	for i in range(-4, 5):
		var x := i * 3.4
		_box(Vector3(0.7, h, 0.7), Vector3(x, h / 2, zc - d / 2 + 0.5), trim_mat)
		_box(Vector3(0.06, h * 0.8, 0.06), Vector3(x, h * 0.45, zc - d / 2 + 0.88), strip)
	# horizontal light bands
	_box(Vector3(w - 1, 0.05, 0.05), Vector3(0, 0.25, zc - d / 2 + 0.2), strip)
	_box(Vector3(w - 1, 0.05, 0.05), Vector3(0, h - 0.6, zc - d / 2 + 0.2), strip)
	for z in [-3.0, 1.0, 5.0, 9.0, 13.0]:
		_box(Vector3(w - 2, 0.06, 0.25), Vector3(0, h - 0.15, z), _emissive(Color(0.8, 0.9, 1.0), 2.5))
	# floor guide lines
	_box(Vector3(SPACING * 5, 0.012, 0.04), Vector3(0, 0.006, 1.6), _emissive(CYAN, 2.0))

func _build_plinths() -> void:
	var plinth_mat := _pbr("DiamondPlate008C", 1.2, Color(0.55, 0.58, 0.62))
	var rim_mat := _emissive(CYAN, 6.0)
	var ruler_mat := _emissive(Color(0.9, 0.95, 1.0), 1.5)
	for i in HEROES.size():
		var hero: Dictionary = HEROES[i]
		var base := Node3D.new()
		base.position = Vector3((i - 2) * SPACING, 0, 0)
		add_child(base)
		var cyl := MeshInstance3D.new()
		var cm := CylinderMesh.new()
		cm.top_radius = 1.0
		cm.bottom_radius = 1.1
		cm.height = 0.3
		cm.radial_segments = 48
		cyl.mesh = cm
		cyl.material_override = plinth_mat
		cyl.position.y = 0.15
		base.add_child(cyl)
		var ring := MeshInstance3D.new()
		var tm := TorusMesh.new()
		tm.inner_radius = 1.0
		tm.outer_radius = 1.05
		tm.rings = 64
		ring.mesh = tm
		ring.material_override = rim_mat
		ring.position.y = 0.3
		base.add_child(ring)
		# height reference ruler with 0.5 m ticks
		var hh: float = hero["h"]
		var rx := 1.35
		_box(Vector3(0.02, hh, 0.02), Vector3(rx, 0.3 + hh / 2, 0), ruler_mat, base)
		var t := 0.0
		while t <= hh + 0.001:
			_box(Vector3(0.12, 0.012, 0.012), Vector3(rx + 0.05, 0.3 + t, 0), ruler_mat, base)
			t += 0.5
		_box(Vector3(0.22, 0.016, 0.016), Vector3(rx, 0.3 + hh, 0), _emissive(CYAN, 4.0), base)
		var hl := Label3D.new()
		hl.text = "%d см" % int(round(hh * 100))
		hl.font_size = 48
		hl.pixel_size = 0.004
		hl.position = Vector3(rx, 0.42 + hh, 0)
		hl.billboard = BaseMaterial3D.BILLBOARD_ENABLED
		hl.modulate = Color(0.8, 0.95, 1.0)
		base.add_child(hl)
		var nl := Label3D.new()
		nl.text = hero["name"]
		nl.font_size = 72
		nl.pixel_size = 0.005
		nl.position = Vector3(0, 0.33, 1.25)
		nl.rotation_degrees.x = -70
		nl.modulate = CYAN
		base.add_child(nl)
		var tt := Node3D.new()
		tt.position.y = 0.3
		base.add_child(tt)
		_turntables.append(tt)
		_models.append(null)
		_anim_players.append(null)
		_anim_idx.append(0)
		_load_hero(i)

func _load_hero(i: int) -> void:
	var tt := _turntables[i]
	if _models[i]:
		_models[i].queue_free()
		_models[i] = null
	var hero: Dictionary = HEROES[i]
	var path := HERO_DIR + "hero_%s_lod%d.glb" % [hero["id"], _lod]
	var node: Node3D = null
	if ResourceLoader.exists(path):
		var ps = load(path)
		if ps is PackedScene:
			node = ps.instantiate()
	if node == null and FileAccess.file_exists(path):
		var doc := GLTFDocument.new()
		var st := GLTFState.new()
		if doc.append_from_file(ProjectSettings.globalize_path(path), st) == OK:
			node = doc.generate_scene(st)
	if node == null:
		node = _placeholder(hero)
	tt.add_child(node)
	HeroEyeMaterials.apply(node)
	_models[i] = node
	_anim_players[i] = _find_anim_player(node)
	if _anim_players[i]:
		_play_anim(i, _anim_idx[i])
	if _fur:
		_apply_fur(i, true)

# ---------- shell fur (F) ----------
func _apply_fur(i: int, on: bool) -> int:
	var n := 0
	if _models[i] == null:
		return n
	for mi in _models[i].find_children("*", "MeshInstance3D", true, false):
		var m: Mesh = mi.mesh
		if m == null:
			continue
		for s in m.get_surface_count():
			if (m.surface_get_format(s) & Mesh.ARRAY_FORMAT_COLOR) == 0:
				continue
			var base := mi.get_active_material(s) as BaseMaterial3D
			if base == null or base.resource_name.begins_with("eye_"):
				continue
			base.vertex_color_use_as_albedo = false   # colour carries only the fur mask
			if not on:
				base.next_pass = null
				continue
			var prev: ShaderMaterial = null
			for k in FUR_SHELLS:
				var sm := ShaderMaterial.new()
				sm.shader = FUR_SHADER
				sm.set_shader_parameter("shell_h", float(k + 1) / FUR_SHELLS)
				sm.set_shader_parameter("albedo_tex", base.albedo_texture)
				if prev == null:
					base.next_pass = sm
				else:
					prev.next_pass = sm
				prev = sm
			n += 1
	return n

# ---------- animation (rigged GLBs) ----------
func _find_anim_player(n: Node) -> AnimationPlayer:
	if n is AnimationPlayer:
		return n
	for c in n.get_children():
		var r := _find_anim_player(c)
		if r:
			return r
	return null

func _anim_name(ap: AnimationPlayer, base: String) -> String:
	for a in ap.get_animation_list():
		if a == base or a.ends_with("/" + base) or a.to_lower().ends_with(base):
			return a
	return ""

func _available_anims(i: int) -> Array:
	var ap: AnimationPlayer = _anim_players[i]
	var out := []
	if ap == null:
		return out
	for b in ANIM_CYCLE:
		if _anim_name(ap, b) != "":
			out.append(b)
	return out

func _play_anim(i: int, idx: int) -> void:
	var ap: AnimationPlayer = _anim_players[i]
	var avail := _available_anims(i)
	if ap == null or avail.is_empty():
		return
	_anim_idx[i] = idx % avail.size()
	var nm := _anim_name(ap, avail[_anim_idx[i]])
	var anim := ap.get_animation(nm)
	if anim:
		anim.loop_mode = Animation.LOOP_LINEAR
	ap.play(nm, 0.25)

func _anim_label(i: int) -> String:
	var avail := _available_anims(i)
	if avail.is_empty():
		return ""
	return " · анимация: %s (A)" % avail[_anim_idx[i] % avail.size()]

func _placeholder(hero: Dictionary) -> Node3D:
	var n := Node3D.new()
	var mi := MeshInstance3D.new()
	var cap := CapsuleMesh.new()
	var hh: float = hero["h"]
	cap.height = hh
	cap.radius = hh * 0.17
	mi.mesh = cap
	var m := StandardMaterial3D.new()
	m.albedo_color = Color(0.4, 0.45, 0.5)
	m.metallic = 0.5
	m.roughness = 0.4
	mi.material_override = m
	mi.position.y = hh / 2
	n.add_child(mi)
	var l := Label3D.new()
	l.text = "%s\n(нет GLB)" % hero["name"]
	l.font_size = 64
	l.pixel_size = 0.004
	l.position.y = hh + 0.25
	l.billboard = BaseMaterial3D.BILLBOARD_ENABLED
	n.add_child(l)
	return n

func _build_camera_and_ui() -> void:
	_cam = Camera3D.new()
	_cam.fov = 40
	_cam.near = 0.05
	add_child(_cam)
	var cl := CanvasLayer.new()
	add_child(cl)
	_label = Label.new()
	_label.position = Vector2(32, 24)
	_label.add_theme_font_size_override("font_size", 30)
	_label.add_theme_color_override("font_color", Color(0.75, 0.95, 1.0))
	_label.add_theme_color_override("font_outline_color", Color.BLACK)
	_label.add_theme_constant_override("outline_size", 6)
	cl.add_child(_label)
	var help := Label.new()
	help.text = "1-5 / ←→ герой   ЛКМ/ПКМ вращение   колесо зум   Space турнтейбл   L LOD   A анимация   F мех"
	help.anchor_top = 1.0
	help.anchor_bottom = 1.0
	help.position = Vector2(32, -48)
	help.add_theme_font_size_override("font_size", 18)
	help.add_theme_color_override("font_color", Color(0.6, 0.7, 0.8))
	cl.add_child(help)

func _select(i: int, snap := false) -> void:
	_cur = clampi(i, 0, HEROES.size() - 1)
	var hero: Dictionary = HEROES[_cur]
	var hh: float = hero["h"]
	_focus_target = _turntables[_cur].global_position + Vector3(0, hh * 0.5, 0)
	_dist = hh * 1.6 + 0.9
	if snap:
		_focus = _focus_target
	_spot.global_position = _turntables[_cur].global_position + Vector3(0.5, 5.5, 2.5)
	_spot.look_at(_turntables[_cur].global_position + Vector3(0, hh * 0.5, 0))
	var src := "GLB" if not (_models[_cur] and _models[_cur].get_child_count() > 1 and _models[_cur].get_child(1) is Label3D) else "плейсхолдер"
	_label.text = "%s — %s\nрост %d см · LOD%d · %s%s%s" % [hero["name"], hero["role"], int(round(hh * 100)), _lod, src, _anim_label(_cur), " · мех: вкл (F)" if _fur else ""]

func _unhandled_input(e: InputEvent) -> void:
	if e is InputEventKey and e.pressed and not e.echo:
		match e.keycode:
			KEY_1, KEY_2, KEY_3, KEY_4, KEY_5:
				_select(e.keycode - KEY_1)
			KEY_RIGHT:
				_select((_cur + 1) % HEROES.size())
			KEY_LEFT:
				_select((_cur + HEROES.size() - 1) % HEROES.size())
			KEY_SPACE:
				_spin = not _spin
			KEY_A:
				if _anim_players[_cur]:
					_play_anim(_cur, _anim_idx[_cur] + 1)
					_select(_cur)
			KEY_F:
				_fur = not _fur
				for k in HEROES.size():
					_apply_fur(k, _fur)
				_select(_cur)
			KEY_L:
				_lod = 1 - _lod
				for k in HEROES.size():
					_load_hero(k)
				_select(_cur)
	elif e is InputEventMouseMotion and (e.button_mask & (MOUSE_BUTTON_MASK_LEFT | MOUSE_BUTTON_MASK_RIGHT)):
		_yaw -= e.relative.x * 0.006
		_pitch = clampf(_pitch - e.relative.y * 0.004, -1.2, 0.5)
	elif e is InputEventMouseButton and e.pressed:
		if e.button_index == MOUSE_BUTTON_WHEEL_UP:
			_dist = maxf(1.2, _dist * 0.9)
		elif e.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			_dist = minf(14.0, _dist * 1.1)

func _process(dt: float) -> void:
	if _spin:
		for tt in _turntables:
			tt.rotate_y(dt * 0.35)
	_focus = _focus.lerp(_focus_target, clampf(dt * 5.0, 0.0, 1.0))
	_update_cam()

func _update_cam() -> void:
	var dir := Vector3(sin(_yaw) * cos(_pitch), -sin(_pitch), cos(_yaw) * cos(_pitch))
	_cam.global_position = _focus + dir * _dist
	_cam.look_at(_focus)

func _take_shots() -> void:
	DirAccess.make_dir_recursive_absolute(_shots_dir)
	for i in HEROES.size():
		_select(i, true)
		_yaw = 0.35
		_update_cam()
		for f in 12:
			await get_tree().process_frame
		get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("viewer_%s.png" % HEROES[i]["id"]))
	# animated heroes: one shot per animation (3/4 view) + face close-up
	for i in HEROES.size():
		if _anim_players[i] == null:
			continue
		var hid: String = HEROES[i]["id"]
		var hh: float = HEROES[i]["h"]
		for k in _available_anims(i).size():
			_select(i, true)
			_play_anim(i, k)
			_select(i, true)
			_yaw = 0.6
			_update_cam()
			for f in 40:
				await get_tree().process_frame
			get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("viewer_%s_anim_%s.png" % [hid, _available_anims(i)[k]]))
		_play_anim(i, 0)
		_select(i, true)
		_focus = _turntables[i].global_position + Vector3(0, hh * 0.9, 0)
		_focus_target = _focus
		_dist = 1.1
		_yaw = 0.25
		_pitch = -0.05
		_update_cam()
		for f in 20:
			await get_tree().process_frame
		get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("viewer_%s_face.png" % hid))
		# dedicated face close-ups: front / 3/4 / profile (eyes check) + nose macro
		for fv in [["front", 0.0, 0.6, 0.905, 0.0], ["34", 0.7, 0.6, 0.905, 0.0], ["profile", PI * 0.5, 0.6, 0.905, 0.0], ["34L", -0.7, 0.6, 0.905, 0.0], ["profileL", -PI * 0.5, 0.6, 0.905, 0.0], ["eyes", 0.0, 0.34, 0.908, 0.06], ["eyesmacro", 0.0, 0.22, 0.908, 0.06], ["nose", 0.3, 0.32, 0.868, 0.17], ["back", PI, 0.7, 0.88, 0.0], ["back34", PI - 0.8, 0.7, 0.88, 0.0], ["back34L", PI + 0.8, 0.7, 0.88, 0.0]]:
			# per-hero framing: eye height / forward offset from HEROES["eye"], distances scaled by height (egida = 1)
			var eye: Array = HEROES[i].get("eye", [0.908, 0.06])
			var is_eye: bool = fv[0] == "eyes" or fv[0] == "eyesmacro"
			var fh: float = eye[0] if is_eye else fv[3]
			var ff: float = eye[1] if is_eye else fv[4]
			_focus = _turntables[i].global_position + Vector3(0, hh * fh, 0) + _turntables[i].global_transform.basis.z * ff
			_focus_target = _focus
			_dist = fv[2] * (hh / 1.85)
			_yaw = fv[1]
			_pitch = -0.03
			_update_cam()
			for f in 12:
				await get_tree().process_frame
			get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("viewer_%s_face_%s.png" % [hid, fv[0]]))
		if _apply_fur(i, true) > 0:
			_fur = true
			_select(i, true)
			for fv in [["front", 0.0], ["34", 0.7], ["profile", PI * 0.5]]:
				_focus = _turntables[i].global_position + Vector3(0, hh * 0.905, 0)
				_focus_target = _focus
				_dist = 0.6 * (hh / 1.85)
				_yaw = fv[1]
				_pitch = -0.03
				_update_cam()
				for f in 12:
					await get_tree().process_frame
				get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("viewer_%s_face_%s_fur.png" % [hid, fv[0]]))
			_select(i, true)
			_yaw = 0.6
			_update_cam()
			for f in 12:
				await get_tree().process_frame
			get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("viewer_%s_fur.png" % hid))
			_apply_fur(i, false)
			_fur = false
		_pitch = -0.12
	# overview
	_focus = Vector3(0, 1.3, 0)
	_focus_target = _focus
	_yaw = 0.0
	_pitch = -0.22
	_dist = 13.5
	_label.text = "NAEON · пятёрка героев"
	_update_cam()
	for f in 12:
		await get_tree().process_frame
	get_viewport().get_texture().get_image().save_png(_shots_dir.path_join("viewer_overview.png"))
	print("HERO_VIEWER_SHOTS_DONE ", _shots_dir)
	get_tree().quit()
