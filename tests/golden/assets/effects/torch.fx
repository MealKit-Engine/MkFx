@format effect 2

emitter flame
  count 0
  rate 14
  duration 2
  loop yes
  prewarm 1
  lifetime 0.9
  radius 0.06
  spread 0.1
  speed 0.4
  gravity -0.5
  texture textures/flame.png
  columns 4
  rows 3
  frameBlend yes
  upright yes
  size 0 0.5, 0.4 0.9, 1 0.6
  color 0 #FFFFFF, 1 #FF9050
  light 0.6
  lightRange 4

emitter smoke
  count 0
  rate 8
  duration 2
  loop yes
  prewarm 1
  lifetime 1.6
  shape ring
  radius 0.15
  spread 0.2
  speed 0.8
  gravity -0.8
  size 0 0.2, 1 1.1
  color 0 #80808000, 0.3 #80808070, 1 #60606000
  softness 1
  softDepth 0.4
  lit yes
  blend alpha
