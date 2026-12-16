(import "Libraries/constructors.scm" controls-settings flight-bindings)
(export default-controls)

(define default-controls
  (controls-settings
    :mouse-turn-sensitivity 0.25
    :gamepad-turn-sensitivity 1
    :gamepad-turn-dead-zone 0.25
    :invert-mouse-pitch #f
    :invert-mouse-yaw #f
    :invert-gamepad-pitch #f
    :invert-gamepad-yaw #f
    :bindings (flight-bindings
      :Flight.Pitch.KeyboardMouse 'MouseY
      :Flight.Pitch.Gamepad 'Gamepad_LeftY
      :Flight.Yaw.KeyboardMouse 'MouseX
      :Flight.Yaw.Gamepad 'Gamepad_LeftX
      :Flight.Steer.KeyboardMouse 'RightMouseButton
      :Flight.Accelerate.KeyboardMouse 'W
      :Flight.Accelerate.Gamepad 'Gamepad_LeftTriggerAxis
      :Flight.Brake.KeyboardMouse 'S
      :Flight.Brake.Gamepad 'Gamepad_LeftShoulder
      :Flight.Boost.KeyboardMouse 'LeftShift
      :Flight.Boost.Gamepad 'Gamepad_RightShoulder
      :Flight.EmergencyBrake.KeyboardMouse 'X
      :Flight.EmergencyBrake.Gamepad 'Gamepad_FaceButton_Left
      :Flight.FirePrimary.KeyboardMouse 'LeftMouseButton
      :Flight.FirePrimary.Gamepad 'Gamepad_RightTriggerAxis
      :Flight.FireSecondary.KeyboardMouse 'MiddleMouseButton
      :Flight.FireSecondary.Gamepad 'Gamepad_FaceButton_Bottom
      :General.Pause.KeyboardMouse 'Escape
      :General.Pause.Gamepad 'Gamepad_Special_Right)))
