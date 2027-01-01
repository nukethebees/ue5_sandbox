(import "Libraries/constructors.scm" game-settings-state video-settings audio-settings)
(export preferences)
(import "Settings/default-controls.scm" default-controls)

; Omit resolution to use the desktop size.
(define preferences
  (game-settings-state
    :video (video-settings
      :window-mode 'borderless
      :vsync #f
      :frame-rate-limit 0)
    :audio (audio-settings
      :master-volume 1
      :music-volume 1
      :sfx-volume 1
      :ui-volume 1)
    :controls default-controls))
