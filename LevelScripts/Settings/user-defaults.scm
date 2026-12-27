(import "Libraries/constructors.scm" game-settings-state audio-settings)
(export preferences)
(import "Settings/default-controls.scm" default-controls)

(define preferences
  (game-settings-state
    :audio (audio-settings
      :master-volume 1
      :music-volume 1
      :sfx-volume 1
      :ui-volume 1)
    :controls default-controls))
