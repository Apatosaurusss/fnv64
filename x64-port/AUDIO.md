# Audio

`src/bsaudio` plus `src/fallout/audio` is **17 units, 386 functions, 120,264 bytes** (1.05% of the tree). With the staging
units that actually implement the PC backend it is roughly 34 units, 728 functions, 193,488 bytes. The x64 target has no
audio backend yet.

One correction to an earlier assumption: **DirectShow is used only for MP3 music and radio. Video is Bink.**

## Largest units

| Unit | Functions | Bytes |
| --- | ---: | ---: |
| `bsaudio/bsaudiomanager_ob1_variant.cpp` | 68 | 53,541 |
| `fallout/audio/falloutradio.cpp` | 61 | 18,397 |
| `fallout/audio/impactmixer.cpp` | 18 | 14,042 |
| `bsaudio/bsaudiomanager.cpp` | 55 | 7,532 |
| `fallout/audio/falloutaudio.cpp` | 14 | 6,615 |
| `bsaudio/bsaudio.cpp` | 57 | 4,532 |
| `fallout/audio/falloutaudiomedia.cpp` | 27 | 4,425 |
| `bsaudio/bsgamesound.cpp` | 24 | 4,173 |
| `bsaudio/bssoundhandle.cpp` | 37 | 2,067 |

Ranges in `units.json` include cross-attributed outliers (e.g. `bsaudiomanager.cpp` min is `abs`; `impactmixer_ob1_variant`
is a misattributed non-audio function), so address ranges are wider than the audio code.

## Device

`BSWin32AudioInitialization::SetWindow` (`0x00aea230`, 664 bytes) is the entry point:

- `DirectSoundCreate8(NULL, &device, NULL)` — the only `dsound.dll` import, ordinal 11;
- `SetCooperativeLevel(hWnd, 2)` (`DSSCL_PRIORITY`);
- a primary buffer with flags `0x91` (`PRIMARYBUFFER | CTRL3D | CTRLVOLUME`), **created without a `WAVEFORMATEX`**;
- `QueryInterface(IID_IDirectSound3DListener)` and a `BSWin32AudioListener` wrapper;
- manager initialization.

Secondary buffers carry the format: `WAVEFORMATEX` tag 1, 16-bit, source rate and channels; flags `0x2e0` for 2D and
`0x302b0` for 3D.

## Playback

The x64 data model also ports `BGSAcousticSpace::InitItem`: its five `SNAM` sounds and `RDAT` region remain 32-bit
FormIDs, then resolve through typed registry lookups. Missing or wrong-type links are cleared. This is form fixup only;
it does not provide the audio backend.

```
BSSoundHandle::Play            0x00ad8830
 -> BSAudioManager::Play       0x00adb3e0   (queues a 32-bit message)
 -> audio thread: Process      0x00addc00 -> ProcessMessages 0x00addc70
    -> ProcessMessage          0x00adf080   (26,108 bytes: all message semantics)
       -> AudioLoadTask 0x00ae6f50 -> Run 0x00ae7050
 -> BSWin32GameSound::Play     0x00aed080 -> IDirectSoundBuffer8::Play
```

Sources:

- **WAV/PCM** — `BSWin32GameSound::Open` (`0x00aeb270`, 3,447 bytes) reads RIFF through `winmm` `mmio*`, requires
  `wFormatTag == 1`, reads `fmt `/`data ` and optional `smpl` loop points.
- **Ogg** — `OpenOgg` (`0x00aebff0`) creates an Ogg stream; `OggVorbisFile::OpenFile` (`0x00af1e00`) rewrites `.mp3`/`.wav`
  names to `.ogg`, opens through the BSA-aware `FileFinder`, and calls `ov_open_callbacks`/`ov_info`/`ov_pcm_total`;
  `ov_read` feeds PCM.
- **MP3** is never decoded to PCM by the engine: DirectShow does it.

Buffers: 256 preallocated manager messages in a double-buffered list under a critical section, and a per-voice PCM ring
(`SndStream`) refilled by `UpdateStreamBuffer` (`0x00aee580`, 2,817 bytes) from `GetCurrentPosition`.

3D: `ProcessSoundUpdates` (`0x00adddd0`) → `UpdateMovingSounds` (`0x00adea90`) → `SetEmitterPosition` (`0x00aef090`),
which computes attenuation and calls `SetPosition(x, z, y, DS3D_DEFERRED)` — the engine swaps Y/Z and scales by
`DAT_010a3be8`.

## Music and video

Music is MP3 through a DirectShow graph built in `FalloutAudioMedia_ThreadProc` (`0x00830b30`, 4,781 bytes): a custom
`AudReader`/`AudFilter`, then `CoCreateInstance(CLSID_FilterGraph)`, `AddFilter`, `Render`, and `IBasicAudio`,
`IMediaControl`, `IMediaSeeking`, `IMediaEvent`. Playback is synced by seeking when drift exceeds 50 ms; looping is
handled from `IMediaEvent` codes with the loop flag.

Video is Bink, with nine imports: `BinkOpen` (`0x00ec0ac0`), `BinkClose`, `BinkDoFrame`, `BinkCopyToBufferRect`,
`BinkWait`, `BinkNextFrame`, `BinkSetSoundSystem`, `BinkOpenDirectSound`, `BinkPause`. Frames are copied into a locked
texture tile by `DecodeBinkFrame` (`0x00ec14d0`); loading runs on its own thread with a semaphore handshake.

## Blockers

- **Absolute globals**: the device singleton `0x011f6d98`, the manager returned by `0x00ad9060`, the media state block
  `0x011dd300`–`0x011dd368`, path slots `0x011dd0f0`/`0x011dd1f8`, movie singleton `0x0126fac4`.
- **COM through fabricated structs** with hard-coded slot order, and 32-bit `__stdcall` interfaces that cannot load into
  an x64 process.
- **Allocator**: every voice (0x230 bytes), stream (0x24), message (256 preallocated) and PCM buffer comes from the
  32-bit `MemoryManager`.
- **Threading**: one `LibAudioUpdate` thread with a `Sleep(1)` loop, two media threads with 0x4000 stacks, a movie
  loader thread, and DirectSound buffers touched from both the audio thread and the main thread.

## What an x64 backend needs

| Original seam | Replacement |
| --- | --- |
| `IDirectSound8` + primary buffer | XAudio2 mastering voice or WASAPI; XAudio2 is closest |
| `IDirectSoundBuffer8` | `IXAudio2SourceVoice` + `SubmitSourceBuffer`; loop, volume, frequency, position map directly |
| `IDirectSound3DBuffer` / listener | X3DAudio or a small custom panner; honor the Y/Z swap and scale |
| `mmio*` RIFF | own checked RIFF parser (or miniaudio) |
| `libvorbisfile` | 64-bit libvorbis, `stb_vorbis`, or miniaudio |
| DirectShow MP3 | Media Foundation source reader, or minimp3 plus a streamer |
| `binkw32` | 64-bit Bink SDK if licensed, or FFmpeg's Bink decoder |

**miniaudio** is a credible single-file fallback (WASAPI/XAudio2/DirectSound backends plus WAV/MP3/Vorbis and a 3D
engine), but matching DirectSound's exact distance/attenuation and deferred-3D behaviour needs a compatibility layer.

## Caveats

- The tree carries both `/Od` and `/Ob1` copies of the same logical functions (`0x00aeb270` vs `0x00aebff0`; `0x00aefcf0`
  vs `0x00aef090`), so the port must decide which copy the retail PC build calls.
- Some audio functions carry Xbox PDB names (`XAUDIO2::CX2SourceVoice`) but are implemented against DirectSound here; the
  live PC path is the DirectSound/DirectShow one.
