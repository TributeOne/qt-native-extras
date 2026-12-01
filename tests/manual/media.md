# Hand test: the media session

## iPhone

Build and install the gallery (`README.md`, iOS) and open its Media page. Tick off on the
device; note the iOS version and the device. The page's list "From the system" shows every
command and event that arrived.

Now playing
- [ ] Play: the tone is audible. Lock screen and Control Center show "Tone 1", "NativeExtras Gallery", the cover image and a progress bar of 0:30 that runs.
- [ ] Pause on the page: the system's button turns to play and the progress bar stands.
- [ ] Next on the page: title and cover change in the system's controls, the progress bar starts at 0.
- [ ] Drag the page's slider: the system's progress bar jumps to the same position, while playing and while paused.
- [ ] Let it play for a minute (it moves on to the next tones): the system's progress bar and the page's time stay together, also across the change of tone.
- [ ] Leave the page (Back): the system's controls no longer show the gallery, the tone stops.

Commands from the system
- [ ] Pause and play on the lock screen and in Control Center: the tone follows, the page's log shows "Pause requested" and "Play requested".
- [ ] Next and previous in the system's controls: the tone changes, the log shows the request.
- [ ] On "Tone 1" the system's previous button is disabled, on "Tone 3" its next button.
- [ ] Drag the system's progress bar: the tone jumps, the log shows "Seek requested" with the time, the bar stays where it was dropped.
- [ ] "The system may seek" off: the system's progress bar cannot be dragged; on again: it can.
- [ ] Headset button (wired or Bluetooth), once: pauses while playing ("Pause requested"), plays while paused ("Play requested").

Background
- [ ] While playing, go to the home screen and lock the device: the tone plays on, and on to the next tone at the end of one.
- [ ] Paused in the background for a minute, then play from the lock screen: it plays.

Interruptions and outputs
- [ ] Incoming call (or an alarm) while playing: the tone stops, the log shows "Interrupted"; after declining the call "Interruption ended, should resume" and the tone plays on.
- [ ] Start playback in another music app while the tone plays: "Interrupted", the tone stops and stays stopped; the page's button shows Play.
- [ ] Other audio plays, then Play on the page: the other app stops (the session does not mix).
- [ ] Unplug headphones or switch off a Bluetooth headset while playing: "Output disconnected", the tone pauses and does not continue on the speaker.
- [ ] Connect headphones while playing: the tone plays on, nothing in the log.

## Android

Build and install the gallery (`README.md`, Android) and open its Media page. Note the
Android version and the device. "The system's controls" are the media controls in the
notification shade and on the lock screen.

Now playing
- [ ] Play: the tone is audible. The system's controls show "Tone 1", "NativeExtras Gallery", the cover image and a progress bar of 0:30 that runs.
- [ ] Pause on the page: the system's button turns to play and the progress bar stands.
- [ ] Next on the page: title and cover change in the system's controls, the progress bar starts at 0.
- [ ] Drag the page's slider: the system's progress bar jumps to the same position, while playing and while paused.
- [ ] Leave the page (Back): the system's controls no longer show the gallery, the tone stops.

Commands from the system
- [ ] Pause and play in the system's controls: the tone follows, the page's log shows "Pause requested" and "Play requested".
- [ ] Next and previous in the system's controls: the tone changes, the log shows the request.
- [ ] On "Tone 1" the system's controls have no previous button, on "Tone 3" no next button.
- [ ] Drag the system's progress bar: the tone jumps, the log shows "Seek requested" with the time.
- [ ] "The system may seek" off: the system's progress bar cannot be dragged; on again: it can.
- [ ] Headset button (wired or Bluetooth), once: pauses while playing, plays while paused.
- [ ] Android 12 or older: the notification has the buttons previous, play or pause and next, and they work.

Background
- [ ] While playing, go to the home screen and lock the device: the tone plays on, and on to the next tone at the end of one.
- [ ] Pause from the lock screen, wait a minute, play from the lock screen: it plays.
- [ ] Tap the notification: the gallery comes to the front.

Interruptions and outputs
- [ ] Incoming call while playing: the tone stops, the log shows "Interrupted"; after declining the call "Interruption ended, should resume" and the tone plays on.
- [ ] Start playback in another music app while the tone plays: "Interrupted", the tone stops and stays stopped; the page's button shows Play.
- [ ] Other audio plays, then Play on the page: the other app stops.
- [ ] A navigation app speaks while the tone plays: the tone gets quieter and louder again, nothing in the log.
- [ ] Unplug headphones or switch off a Bluetooth headset while playing: "Output disconnected", the tone pauses and does not continue on the speaker.

## macOS

Build the gallery (`README.md`, macOS), start it and open its Media page. Note the macOS
version. "Now Playing" is the module of that name in Control Center (or its item in the
menu bar, if it is set to show there).

Now playing
- [ ] Before Play: if another app's item is in Now Playing, it stays there.
- [ ] Play: the tone is audible. Now Playing shows "Tone 1", "NativeExtras Gallery", the cover image and a progress bar of 0:30 that runs.
- [ ] Pause on the page: the system's button turns to play and the progress bar stands.
- [ ] Next on the page: title and cover change in Now Playing, the progress bar starts at 0.
- [ ] Drag the page's slider: the system's progress bar jumps to the same position, while playing and while paused.
- [ ] Let it play for a minute (it moves on to the next tones): the system's progress bar and the page's time stay together, also across the change of tone.
- [ ] Leave the page (Back): Now Playing no longer shows the gallery, the tone stops.

Commands from the system
- [ ] Pause and play in Now Playing: the tone follows, the page's log shows "Pause requested" and "Play requested".
- [ ] Next and previous in Now Playing: the tone changes, the log shows the request.
- [ ] On "Tone 1" the system's previous button is disabled, on "Tone 3" its next button.
- [ ] Drag the system's progress bar: the tone jumps, the log shows "Seek requested" with the time, the bar stays where it was dropped.
- [ ] "The system may seek" off: the system's progress bar cannot be dragged; on again: it can.
- [ ] The keyboard's play/pause key: pauses while playing ("Pause requested"), plays while paused ("Play requested"). The next and previous keys change the tone.
- [ ] The same keys while another app's window is in front: the gallery still follows.
- [ ] Headset button (wired or Bluetooth), once: pauses while playing, plays while paused.

Other apps and outputs
- [ ] Start playback in another app while the tone plays: both are audible, nothing in the log. Now Playing shows the other app; after Pause and Play on the page it shows the gallery again.
- [ ] Unplug headphones or switch off a Bluetooth headset while playing: the tone plays on at another output, and the log does not show "Output disconnected". Note what the log does show: some headsets make the system send a pause.
