class_name ViewmodelAudioDriver
extends Node

# Dedicated SFX driver reacting to FpsCharacterController signals.
# Procedural weapon/camera motion is owned exclusively by FpsCameraViewmodel.

@export var controller_path: NodePath
@export var positional_audio_path: NodePath

@export_group("Audio Streams (optional)")
@export var sfx_land_stream: AudioStream
@export var sfx_slide_stream: AudioStream
@export var sfx_mantle_stream: AudioStream
@export var sfx_fire_stream: AudioStream
@export var sfx_weapon_mech_stream: AudioStream
@export var sfx_weapon_tail_stream: AudioStream
@export var sfx_casing_stream: AudioStream

var _controller: FpsCharacterController
var _positional_audio: PositionalAudioSystem
var _sfx_player: AudioStreamPlayer3D
var _weapon_player: AudioStreamPlayer3D

func _ready() -> void:
	_controller = get_node_or_null(controller_path) as FpsCharacterController
	_positional_audio = get_node_or_null(positional_audio_path) as PositionalAudioSystem

	_sfx_player = AudioStreamPlayer3D.new()
	_sfx_player.bus = &"SFX"
	add_child(_sfx_player)

	_weapon_player = AudioStreamPlayer3D.new()
	_weapon_player.bus = &"Weapons"
	add_child(_weapon_player)

	if _controller:
		_controller.state_changed.connect(_on_state_changed)
		_controller.landed.connect(_on_landed)
		_controller.slide_started.connect(_on_slide_started)
		_controller.shot_fired.connect(_on_shot_fired)

func set_positional_audio(audio_sys: PositionalAudioSystem) -> void:
	_positional_audio = audio_sys

func _on_state_changed(_previous_state: int, new_state: int) -> void:
	if new_state == FpsCharacterController.STATE_MANTLE or new_state == FpsCharacterController.STATE_VAULT:
		_play_sfx(_sfx_player, sfx_mantle_stream)

func _on_landed(_impact_speed: float) -> void:
	_play_sfx(_sfx_player, sfx_land_stream)

func _on_slide_started(_direction: Vector3, _initial_speed: float) -> void:
	_play_sfx(_sfx_player, sfx_slide_stream)

func _on_shot_fired(_kick_z: float, _pitch_rad: float, _yaw_rad: float, _roll_rad: float) -> void:
	if _positional_audio:
		var origin := _controller.global_position + Vector3(0.0, 1.55, 0.0) if _controller else Vector3.ZERO
		_positional_audio.play_layered_weapon_shot(
			origin,
			true,
			sfx_weapon_mech_stream,
			sfx_fire_stream,
			sfx_weapon_tail_stream
		)
	else:
		_play_sfx(_weapon_player, sfx_fire_stream)

func _play_sfx(player: AudioStreamPlayer3D, stream: AudioStream) -> void:
	if stream and player:
		player.stream = stream
		player.play()
