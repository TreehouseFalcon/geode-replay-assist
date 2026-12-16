# v1.0.4

- Fixes an issue where a handful of levels removed from The Safe would present as playable. If you spend a key unlocking the recall, you are not able to load the level. If you've ran into this issue on one of these levels, your keys spent will be restored next time you launch the game with this update installed. **_Your save and standings on in-game leaderboards are still considered legitimate._** Credit to [yuchan] for reporting this issue.

## v1.0.2/v1.0.3

- Fixes an issue where sometimes beating the most recent timed variant of a level would not save progress ([herobrain100]). If you run into an issue like this on a version >=1.0.2, please report it to me through Discord directly by joining the Geode SDK server.
- Changes `pushScene` to `replaceScene` when opening a recall variant to prevent stacking

## v1.0.1

- Fixes issue on Android where timed level variants would sometimes show incorrect progress on LevelInfoLayer despite game stats being correct **(no stat loss)** ([yuchan])

## v1.0.0

First stable release!
Please report any bugs to me through **Github Issues** linked on the mod page.

- Updates node-ids to 1.24.1

## v0.4.0

- Adds the ability to claim reward chests from all types of completed replay variants! ([Krysutek])
- Fixes quick screen flash when opening a recall variant with a different background color than the current level

## v0.3.2

- Adds showcase screenshot to mod description

## v0.3.1

- Fixes bug where you could play the current timed variant of a daily/weekly/event for free without skipping a previously cached level first
- Fixes recently-minted timed levels check skipping the most recent level

## v0.3.0

- Recently-minted timed levels (Daily, Weekly, Event) are now immediately detected on game launch if they are present on the first page of their respective safe. Gauntlet evaluation has also been reworked, so newly-released gauntlets should be immediately detectable on game launch as well
- There is now a loading indicator displayed if some resources are still being loaded to determine the full set of available recalls for a level
- Renamed "Online" recall variant to "Browse"
- Undiscovered gauntlet variants render the same sprite to prevent spoilers
- Fixed issue where level creator name was left unloaded when switching from timed -> browse variant

## v0.2.0

### <cy>If you did not see the Recall Assist button on level pages within the last few days, this was due to an error in the <cr>Death Tracker mod</c> that hid the button for this mod. The issue has been resolved.</c>

- Levels that are part of gauntlets that had replacements in the past now correctly let you access the gauntlet variant

## v0.1.2

- Fixes iOS not detecting progress on replay variants other than standard online ones
- Fixes iOS and macOS not rendering completed variant sprites correctly

## v0.1.1

- Fixes the most recent Event level requiring keys to unlock in the recalls available menu

## v0.1.0

- Initial release!

[Krysutek]: user:7944593
[yuchan]: user:19480446
[herobrain100]: user:20366502
