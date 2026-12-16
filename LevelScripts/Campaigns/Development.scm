(import "Libraries/constructors.scm" (campaign make-campaign))
(export campaign)

(define campaign
  (make-campaign
    :id 'development
    :title "Development"
    :levels '(dev-three-second-failure)))
