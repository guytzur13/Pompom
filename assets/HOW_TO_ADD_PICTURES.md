# Pompom pictures

Put pictures of Pompom in this folder and the game will use them automatically.
If there is no `pet_idle.png`, the built-in plush that the code paints itself is used.

| File | When it's shown | Required? |
|---|---|---|
| `pet_idle.png` | Normal state (also the fallback for any missing picture) | **Yes** |
| `pet_happy.png` | After you click it | Recommended |
| `pet_sleep.png` | Asleep | Recommended |
| `pet_hungry.png` | Hungry | Optional |
| `pet_eat.png` | Eating (without it, a cookie is drawn in front of it) | Optional |
| `pet_blink.png` | A split second during a blink – exactly like idle but with eyes closed | Optional |

PNG or JPG both work. A white or plain background is removed automatically, and empty margins are cropped.

## Prompts for an image generator (ChatGPT / Gemini etc.)

### Robot version
**1. pet_idle**
```
A cute original little robot character, high quality 3D render, glossy white plastic.
A big rounded head with a dark black glass screen as a face, showing two glowing cyan oval eyes
and a small glowing cyan smile. A thin antenna on top with a small glowing cyan ball.
A small rounded white body with a little battery indicator on the chest (4 green bars).
Short dark-gray segmented arms with round white hands, two round white feet.
Full body, front view, standing, centered, nothing cropped. Soft studio lighting.
Plain pure white background, no text, no logo, no brand marks.
```
For the other moods use the same lines as below ("The exact same character..."), and describe the screen face:
- happy: glowing eyes as happy upside-down U shapes, big glowing smile, pink glow on the screen cheeks, arms raised
- sleep: screen dimmed, closed eyes as curved lines, head tilted, arms down
- hungry: glowing amber eyes, worried look, battery on the chest almost empty and red
- eat (charging): a yellow lightning bolt on the chest battery, a few blue sparks, happy closed eyes
- blink: identical to idle, eyes as short horizontal lines

Note: the robot is white, so ask for a **light gray** background (not white) or a transparent PNG; otherwise automatic removal may eat into the robot.

### Plush version

Create the main picture first, then each extra picture **in the same chat** so the character stays consistent.

**1. pet_idle**
```
A cute original plush toy character, high quality 3D render. A round, chubby little creature
covered in long, soft, fluffy lilac-lavender fur. Two small round bear-like ears with pale pink
insides. Shiny black bead eyes with small white highlights, a tiny cat-like "w" shaped smile,
soft pink blush on the cheeks. Short stubby arms and two short round feet. Full body, front view,
standing, centered, nothing cropped. Soft studio lighting. Plain pure white background,
no shadow on the background, no text, no logo.
```

**2. pet_happy**
```
The exact same character, same style, lighting and framing. Now very happy: eyes closed in
happy upside-down U shapes, mouth open in a big smile, both arms raised up in the air.
Plain pure white background.
```

**3. pet_sleep**
```
The exact same character, same style, lighting and framing. Now peacefully asleep while
standing: eyes closed, relaxed calm face, arms resting down, slightly slouched.
Plain pure white background.
```

**4. pet_hungry**
```
The exact same character, same style, lighting and framing. Now hungry: big pleading shiny eyes,
small sad mouth, both hands holding its tummy. Plain pure white background.
```

**5. pet_eat**
```
The exact same character, same style, lighting and framing. Now happily eating a chocolate chip
cookie held in both hands, taking a bite, a few crumbs. Plain pure white background.
```

**6. pet_blink** – the easiest way: upload pet_idle and ask
```
Edit this image: change only the eyes so they are gently closed (curved lines). Keep everything else identical.
```

## Tips
- Square images (1024×1024) work best. The size of the drawn character can be changed via `m_imageHeight` in `Pet.h`.
- Ask for exactly the same framing in every picture (full body, centered); otherwise the character will "jump" when switching moods.
- If the character is white or cream colored, automatic background removal may eat into the fur. In that case, ask for a transparent PNG or a colored background.
- If one picture doesn't fit the others, regenerate just that one. You don't have to replace them all.
