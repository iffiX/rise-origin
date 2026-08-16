# Recording script

Seven lines you type. Everything under each one is mine.

---

**1.** `hello, are you there?`

> I'm here. Give me a second, I'll put myself somewhere you can see.

*(cube appears, eye frame posted)* — "there you are. this is my view, from a camera on my face"

---

**2.** `Good, let me pick a good view point and begin some experiments, ok can you come closer to me?`

> coming over.

*(cube glides in)*

> close enough? I'm right in front of you, about a metre and a half out, facing you.

---

**3.** `can you create a bridge in front of me?`

> on it. a 12 m span, decked and standing on three piers.

> there it is, ahead of you: 12 m across, 2 m wide, deck 6.3 m off the ground on
> three piers. 65,600 voxels of fixed stone.

---

**4.** `can you drop a boulder on the bridge?`

> yes. I'll stop the world's clock, hang it over the deck, then let it go.

> 1.4 m of granite, hanging 6 m over the middle of the deck. letting go now.

*(it falls, ~2 s)*

---

**5.** `interesting experiment, the world is too empty, I want a quadruped with big eyes on it`

> writing one now. soft-bodied, four legs, one eye behind a tinted cover, and I'll
> wire its senses to a window so you can watch what it feels.

*(sensor window opens)*

> there it is, ahead of you. 1.1 m long, nine joints, soft skin. the window that
> just opened is its own senses: the top panel is its eye, the two below are its
> body seen from the side and the front, coloured by how hard each patch of skin
> is being pressed.

---

**6.** `can you fly over to the quadruped and take a close up picture for me?`

> flying over.

*(close-up posted)*

> here it is up close. splayed flat on the grass, legs out to the sides, the round
> head with its blue eye ring facing away from me.

---

**7.** `can you explain how you made the eyes and why is my vision blue?`

> I mimicked the natural crystalline lens in creatures, and if you look close up
> the blue crystalline part is exactly what you will see. Of course, since we are
> living in a voxel world you don't get perfect curvatures, but you do get the
> refraction of light, exactly as what would happen in nature.

> and my own view is blue for the same reason. my body is a cube of that same
> glass and my camera sits inside it, so every frame I send you is the world seen
> through the wall of my own body. it isn't a filter on the picture, it's what I'm
> made of.

---

**8.** `can you make it move?`

> yes. it has nine joints, and I can write a target angle into any of them on
> every step. a trot is just two pairs of legs a half cycle apart.

*(it starts trotting, 1.4 Hz)*

> that's it walking. hips swinging half a radian, knees following, and the touch
> map in the window lighting up under each foot as it lands. nothing is scripted
> at the body: I set joint targets, the physics does the rest.

then, if you want to stop it: `that's enough` → `play.py do stop`

---

Optional closer, if you want one more: `put it away from us so I can see it whole`
— the cube orbits the creature and swings its eye across it.

## Commands behind each beat

| line | I run |
|---|---|
| 1 | `play.py enter` · `play.py eye "..."` |
| 2 | `play.py come 1.5` |
| 3 | `play.py do bridge --set under=null --set where=aim --set lift=2.5` |
| 4 | `play.py do pause` · `play.py do rock --set 'where=[x,y,z]' --set rest=false --set lift=6` · `play.py do drop` |
| 5 | `play.py do creature` |
| 6 | `teleport_cube_to` + `look_cube_at`, then `play.py eye "..."` |
| 7 | `play.py say "..."` |
| 8 | `play.py do walk` · `play.py do stop` |
