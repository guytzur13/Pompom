# Pompom pictures

Put pictures of Pompom in this folder and the game will use them automatically.
If there is no `pet_idle.png`, the built-in robot that the code paints itself is used.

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


## Tips
- Square images (1024×1024) work best. The size of the drawn character can be changed via `m_imageHeight` in `Pet.h`.
- Ask for exactly the same framing in every picture (full body, centered); otherwise the character will "jump" when switching moods.
- If the character is white or cream colored, automatic background removal may eat into the fur. In that case, ask for a transparent PNG or a colored background.
- If one picture doesn't fit the others, regenerate just that one. You don't have to replace them all.
