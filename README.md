# CouchSync

**Watch movies with friends, properly in sync.** CouchSync is a desktop media player (built on mpv, so it plays just about anything) with watch-together built in. Send friends a room code, open the same film, and it stays in step for everyone.

> **Status: early, but it works.** Playback, rooms and sync are in. Everyone still needs their own copy of the same file; streaming from the host and matching different releases come next (see [`docs/ROADMAP.md`](docs/ROADMAP.md)).

## How to use it

1. Open a video, then click **Start room**. The invite is copied for you.
2. Send it to your friends. They open CouchSync, click **Join room**, paste the code, and open the same video.

No account and no server. The room runs in your app, and messages pass, encrypted, through free public relays. Those relays come with no guarantee; if you prefer your own server, see [`docs/DEPLOY.md`](docs/DEPLOY.md).

## Why another one?

Syncplay works, but it feels janky:

| Syncplay | CouchSync |
|---|---|
| Remote-controls an external player and polls it | The player is built in, so it knows the exact playback position |
| Fixes drift by seeking (stutters, rewinds) | Fixes small drift by speeding up or slowing down by a few percent, so nobody notices; seeks only for big jumps |
| No clock sync between people | NTP-style clock sync, so "position 12:04" means the same moment for everyone |
| Different files: just a name/size warning | *(planned)* Different files are aligned by audio fingerprint (different encodes, PAL speed-up, even different cuts) |
| Everyone needs their own file | *(planned)* Friends without the file can stream it from the host |

## Features

- Plays everything mpv plays; hardware decoding is optional
- Rooms with a code: no account, no server
- Smooth sync: clock sync, small speed corrections, and waiting for whoever is buffering
- Tells you when a new version is out
- Continue watching screen, five skins, room chat, your own subtitles and audio track

## Planned

- Same film, different file: automatic alignment by audio fingerprint
- Stream from the host to friends who don't have the file
- Reactions, voice chat

## Platform

Windows first. Linux and macOS later (the stack is cross-platform).

## License

GPL-3.0 (see [`LICENSE`](LICENSE)). CouchSync builds on mpv, FFmpeg, Qt and Chromaprint.

## Disclaimer

CouchSync is a player and sync tool. It doesn't provide, index or host any content. You're responsible for what you play and share.
