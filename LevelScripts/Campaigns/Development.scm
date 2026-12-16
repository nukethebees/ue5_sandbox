(import "Libraries/constructors.scm" (campaign make-campaign))
(export campaign)

(define campaign
  (make-campaign
    :id 'development
    :title "Development"
    :level-ids '(dev-three-second-failure)))
