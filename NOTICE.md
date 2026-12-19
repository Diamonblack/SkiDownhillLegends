# Credits and third-party material

Ski Downhill Legends uses Unreal® Engine. Unreal® is a trademark or registered trademark of Epic Games, Inc. in the United States of America and elsewhere.

Unreal® Engine, Copyright 1998 – 2026, Epic Games, Inc. All rights reserved.

[Unreal Engine terms](https://www.unrealengine.com/eula/unreal) apply separately. No rights in Unreal Engine source or tools are granted here.

Course geometry in [PisteData.h](https://github.com/Diamonblack/SkiDownhillLegends/blob/main/Source/AlpinRacing/Core/PisteData.h) includes derived data from OpenSkiData / OpenSkiMap.org, © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/), Skimap.org, Who’s On First and © Mapterhorn. The derived course database is available at the link above under ODbL 1.0. Kitzbühel elevation data from Land Tirol – data.tirol.gv.at. Course lines and gates are approximations.

Remaster2027 archives, third-party rider models, equipment, textures, logos and screenshots are excluded from the code license. Their presence does not establish redistribution permission. The standalone preview uses the procedural skier and excludes the Remaster2027 archives and imported SC16 courses.

## Audio

[SkiContact.pcm](Content/Alpine/Data/SkiContact.pcm) uses excerpts from [Alpine_ski_POV - - Stereo Out.wav](https://freesound.org/people/Lydmakeren/sounds/567839/) by Lydmakeren, released under [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). The 50–59 s and 98–107 s excerpts were filtered and recombined into two stereo loops for ski glide and edge contact.

The menu uses the project owner's supplied recording of “Alpine Velocity” (artist metadata: oceanicsheaf), converted to MP3. The code license does not apply to this music.

### Start and finish area

The stereo cues in [Venue](Content/Alpine/Data/Venue/) use edited excerpts from these CC0 recordings on Freesound.

- [applause.wav](https://freesound.org/people/cognito%20perceptu/sounds/57587/) by cognito perceptu
- [072510_crowd_applause_05.wav](https://freesound.org/people/moxobna/sounds/102104/) by moxobna
- [Local Football Crowd Cheering](https://freesound.org/people/Eightmate/sounds/752672/) by Eightmate
- [Locking in skiing shoes](https://freesound.org/people/13GPanska_Lakota_Jan/sounds/378358/) by 13GPanska_Lakota_Jan
- [Alpine_ski_POV - - Stereo Out.wav](https://freesound.org/people/Lydmakeren/sounds/567839/) by Lydmakeren

The cues combine filtered, layered recordings with synthesized start-gate resonance. The original announcements were synthesized locally with Piper using [Thorsten](https://huggingface.co/rhasspy/piper-voices/blob/main/de/de_DE/thorsten/medium/MODEL_CARD) and [Paola](https://huggingface.co/rhasspy/piper-voices/blob/main/it/it_IT/paola/medium/MODEL_CARD). The stadium voice uses band limiting, saturation and delayed reflections. No voice models are included.
