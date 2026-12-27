@format effect 2

emitter shards
  count 14
  lifetime 1.6
  spread 0.6
  speed 5
  gravity 9
  collide world
  bounce 0.3
  spin 1
  draw mesh
  model models/shard.glb
  size 0 0.5, 0.8 0.5, 1 0
  color #D0D8FF

emitter stain
  count 1
  lifetime 1.6
  radius 0
  speed 0
  gravity 0
  size 0 0.4, 1 1.6
  color 0 #503080, 0.7 #503080, 1 #FFFFFF
  softness 1
  blend multiply

emitter rings
  count 3
  lifetime 1
  radius 0.4
  speed 0.4
  gravity 0
  shader rings
  size 0 0.4, 1 1.2
  color 0 #60FF90, 1 #60FF9000
