# Pompom 🤖💜 – a desktop pet in C++ / SFML

> 🚧 **Work in progress.** Pompom is turning into a private, offline personal study assistant: a cute robot that lives in the macOS Dock, explains lecture slides, and keeps track of college deadlines – with an AI model that runs entirely on the Mac.

Pompom is a little desktop companion that lives in a borderless window. It has two built-in looks (press **L** to switch):
- **Robot** (default): white and glossy, with a dark screen for a face whose glowing eyes change expression. Its antenna light pulses, and the **battery on its chest** shows how hungry it is. Feeding it = **charging** (a lightning bolt and sparks).
- **Plush**: a fluffy lilac creature whose fur is painted strand by strand.

Both looks are painted procedurally when the app starts (`FurTexture`): fake 3D lighting, specular highlights for the plastic, and thousands of fur strands for the plush. Painting happens at 2x resolution for smooth edges, and each part becomes an `sf::Texture`, so drawing it during the game is cheap.

## Pompom's brain 🧠 (local, private)
- **A local AI model:** [DictaLM 3.0](https://arxiv.org/abs/2602.02104) (1.7B, trained for Hebrew) running in [Ollama](https://ollama.com) on this Mac. No cloud, no account, no API key. Pompom downloads it on first launch and falls back to `qwen3:8b` until it's ready.
- **Privacy:** the code in `Chat_mac.mm` talks ONLY to `http://127.0.0.1:11434` ("this computer"). Turn off WiFi and it keeps working.
- **Chat:** right-click the Dock icon → "💬 שיחה עם פומפום" (or C on the desktop). A native macOS window, and answers arrive word by word (streaming).
- **Expressions:** three dots bounce on the screen while it thinks, and its mouth moves while it answers.
- **Email (from the Mail app on this Mac only):** tools to list, search and read emails, and to open a draft. **There is no send tool**: a draft opens in Mail and only you press Send. It doesn't delete, move or mark anything as read. The first time, macOS asks for permission for Pompom to control Mail.
- How the tools work: the model gets a list of tools (JSON schema). When it asks for a tool, the code runs an AppleScript against Mail (via `osascript`, in the background), returns the result to the model, and the model answers.
- Change the model or personality: `MODEL` and `PERSONALITY` at the top of `Chat_mac.mm`.

## Study tutor 📚
- **Upload slides** (📎 in the chat): PowerPoint (`.pptx`, including speaker notes), PDF (PDFKit), Word (`.docx`) and text files are read on the Mac.
- Pompom teaches them part by part (▶ "next"), cites slide numbers, and ends each part with check questions. Long files are split; asking about "slide 12" sends that part to the model.
- Answers in Hebrew, with English technical terms in parentheses. A filter removes stray Arabic/Chinese characters that small models sometimes mix in.

## College Moodle 🎓
- Connects with a Moodle web-service key, stored in the macOS **Keychain**.
- **Strict allowlist** of 4 read-only Moodle API functions (site info, courses, course contents, calendar deadlines). Nothing else can be called.
- Shows upcoming deadlines, puts a badge on the Dock icon for deadlines in the next 48 hours, and downloads course slides into `~/Documents/Pompom Moodle/`.

## Roadmap
- [x] Desktop/Dock pet with procedural graphics and real-time 3D
- [x] Local chat with email tools (read-only, drafts only)
- [x] Slide tutor (pptx / pdf / docx)
- [x] Moodle deadlines + slide download
- [x] Hebrew-trained local model
- [ ] Long-term memory (stored locally)
- [ ] Reminders and calendar (macOS)
- [ ] Proactive study nudges before deadlines
- [ ] Generate PowerPoint and Excel files

## Real-time 3D (GPU)
The robot is a real 3D model that the graphics card renders every frame (`Robot3D.cpp`):
- **SDF raymarching in a GLSL shader:** each part (head, body, arms, feet, antenna) is a "signed distance function". For every pixel, a ray from a perspective camera "marches" into the scene until it hits the robot.
- **Studio lighting:** soft shadows (including parts shadowing each other), ambient occlusion, reflections of softboxes in the plastic, metal and glass, GGX specular, filmic tone mapping, and a soft shadow on the floor.
- **The face** is drawn with regular 2D code into a texture, and the shader projects it onto the curved 3D glass.
- **Click:** a 360° spin around itself (with easing), so you can see it from every side. The head turns toward your mouse in 3D, and the body sways gently.
- **Efficiency:** pixels outside the robot's bounding sphere are skipped right away. The Dock renders at 4 pixels per unit at 12 fps, the desktop at 2.
- **Fallback:** if the shader can't run on this computer, the 2D robot is used automatically.
- **Light from the face and antenna:** the glowing face tints the white frame around the screen, and the antenna bulb lights the top of the head.
- **Soft plastic (subsurface scattering):** light "enters" the white plastic and comes out a little warmer near the shadow line, like a premium toy.
- **Details:** a seam between the front and back of the head and around the body, two screws on the back of the head, and POMPOM printed on the back.

## Life of its own
- **Springy antenna:** wobbles after jumps, spins and head movements.
- **When nobody's playing with it:** it looks around, has a good stretch, yawns a big yawn before falling asleep, and its head slowly droops (with a couple of little nods) as it dozes off.
- **Rotate with the mouse** (on the desktop): a quick drag rotates it in 3D, and if you "throw" it, it keeps spinning a bit. After a few seconds it turns back to face you. Press and hold, then drag = move the window.
- **Memory:** saves hunger, look, home and sound settings to `~/.pompom`. While you're away it gets a little hungry (slowly).
- **Night:** between 23:00 and 07:00 it falls asleep much faster.
- **Sound:** a short "hi-hi-hiii!" synthesized in code (no files) when it wakes up and when it spins. Turn it off from the Dock menu or with S.
- Charging while it's asleep wakes it up and then charges it.

## Graphics: how it looks 3D (the 2D version)
- **Real 3D shading:** every plastic part is a "superellipsoid" (a 3D shape between a sphere and a rounded box). For each pixel the code computes the surface normal from the height-field slope, then lights it like a 3D studio: a warm key light, a cool fill light, a rim light from behind, a warm bounce from the floor, ambient occlusion, and two specular layers (a sharp highlight + a softbox reflection).
- **Glass screen:** recessed into the head, with a curved reflection, inner shadow, and a thin plastic lip.
- **Metal:** shaded cylinders for the arms and antenna, with grooves between segments.
- **LED eyes:** two layers of soft glow (additive blending) + a nearly white hot core.
- **Contact shadows:** where the head meets the body, under the shoulders and between body and feet.
- **Smooth motion:** arms, head tilt and squash run on damped springs, so every move accelerates, slows and overshoots slightly like a real animated character. Blinks are a smooth curve, and the screen color fades between moods.
- **Resolution:** textures are painted at 3x, the Dock icon is 512x512, and MSAA smooths the edges (with a fallback to whatever level the Mac supports).

## What it does
- Breathes, blinks, and its eyes follow your mouse anywhere on the screen
- **Click it** → it jumps, raises its arms and waves, and hearts come out
- **Right click / F** → feed it (robot: charging with sparks, plush: a cookie)
- **L** → switch between the robot and the plush
- Over time it gets **hungry** (bar at the bottom): big eyes, a sad face, and it its ears wiggle, it flaps its arms and hops to get your attention
- Leave it alone for 25 seconds → it **falls asleep** and Z's float up. **Touch it** → it wakes up and waves at you with a smile.
- **Drag** Pompom anywhere on the screen. **Esc / Q** (after clicking it) quits.

## Living in the Dock (macOS, the default)
- **The Dock icon is Pompom:** it breathes, blinks and falls asleep right in the Dock (the icon is redrawn about 12 times a second).
- **Click the icon:** it wakes up, raises one arm and waves at you with a big smile, and focus goes right back to what you were doing.
- **Right-click the icon:** a menu with ⚡ Charge, Switch look (robot / plush), and Move to desktop.
- On the desktop, press **D** (after clicking it) to send it back to the Dock.
- How it works: `setApplicationIconImage` with a picture drawn on an `sf::RenderTexture`, and the Dock click / Dock menu are added at runtime to the app's delegate (`class_replaceMethod`).

## Living on the desktop (macOS)
- **No window:** the window is fully transparent, so only Pompom shows. Clicks around it go through to whatever is behind it; only Pompom itself "catches" the mouse.
- **Always above other windows** and on every desktop (Space), with no Dock icon.
- **Starts by itself at login:** after a build in CLion, a copy is installed to `~/Applications/Pompom.app`, and on first run Pompom writes `~/Library/LaunchAgents/com.pompom.desktoppet.plist`, so macOS starts it at every login.
- **Only one Pompom:** if you press ▶ in CLion while one is already running, the new one replaces the old.
- The energy bar only shows when the mouse is over Pompom, or when it's hungry.
- To turn off auto-start: delete the file `~/Library/LaunchAgents/com.pompom.desktoppet.plist`.

The macOS code is in `Desktop_mac.mm` (Objective-C++, talks directly to Cocoa's `NSWindow`); on other systems `Desktop_other.cpp` just does nothing.

## Your own pictures 🎨
Want an even more realistic look? Generate pictures of Pompom in an image tool, save them to the `assets` folder,
and the game will use them automatically: it removes the white background, crops, and brings the still picture to life
with breathing, tilting, jumping and a different picture for each mood. All the details and ready-to-use prompts are in
`assets/HOW_TO_ADD_PICTURES.md`. Without pictures, the plush painted in code is used.

## Running it on Mac (CLion)
1. If you don't have it yet: `brew install sfml@2`
2. In CLion: File → Open → choose the `PompomPet` folder (the one with `CMakeLists.txt`)
3. Press ▶ Run

From the terminal:
```bash
cmake -S . -B build && cmake --build build && ./build/PompomPet
```

## Structure
| File | Responsibility |
|---|---|
| `App` | Window, game loop, mouse/keyboard input, dragging, background, hunger bar |
| `Pet` | Pompom's state (mood, hunger, jump, blink) and drawing the plush |
| `Robot.cpp` | Drawing the robot: screen face, antenna, arms, chest battery |
| `FurTexture` | Pixel-by-pixel painting of the plush textures: lighting + fur strands |
| `ImageLoader` | Loading pictures: automatic background removal (flood fill from the edges), cropping, mipmaps |
| `Desktop_mac.mm` | Transparent window, click-through, no Dock icon, auto-start, single instance |
| `Chat_mac.mm` | Chat window, local model (Ollama streaming), email tools, slide tutor |
| `Moodle_mac.mm` | Moodle connection: Keychain, API allowlist, deadlines, slide download |
| `Particle` | Hearts, Z's and crumbs |
| `Draw.h` | Helpers for drawing lines, arcs and circles (no image files needed) |

The mood logic is a simple state machine: `Idle ↔ Hungry`, `Happy` / `Eating` for a few seconds, `Sleeping` until it's clicked.

## Ideas to extend it
- Fun: gets sad if it isn't fed for too long, a ball to play with, evolution after X days
- Saving: write hunger and age to a file on exit (`std::ofstream`) and load them on startup
- Sound: SFML Audio for a "boop" sound on click
- Studying: a Pomodoro timer – Pompom falls asleep during break time
