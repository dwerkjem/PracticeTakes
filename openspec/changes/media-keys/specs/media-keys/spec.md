## ADDED Requirements

### Requirement: System media buttons drive the practice clock
While a score is open, the system's play, pause, play/pause and stop buttons
SHALL do what the control strip's buttons do, whether or not the application is
in front. They SHALL NOT start a recording.

#### Scenario: Play from another window
- **WHEN** a score is open, another application is in front, and play/pause is
  pressed
- **THEN** the clock starts, counting in as the Play button does

#### Scenario: Stop
- **WHEN** the clock is running and stop is pressed
- **THEN** the clock stops and returns to the start of the loop, or of the score

### Requirement: Next and previous move by a bar
Next SHALL move to the next bar. Previous SHALL move to the start of the current
bar when more than one beat into it, and to the bar before otherwise. Neither
SHALL do anything while a take is recorded or a count-in is sounding, and next
SHALL do nothing in the last bar.

#### Scenario: Previous, just into a bar
- **WHEN** the clock is less than a beat into bar 5 and previous is pressed
- **THEN** the clock moves to the start of bar 4

#### Scenario: During a take
- **WHEN** a take is being recorded and next is pressed
- **THEN** the clock's position does not jump

### Requirement: The desktop shows the open score
While a score is open, the system's media controls SHALL show its title and
composer, and whether it is playing, paused or stopped. A position chosen in
those controls SHALL move the clock there.

#### Scenario: A different score
- **WHEN** another score is opened
- **THEN** the system's media controls show the new title and composer

### Requirement: The application is a player only when it has something to play
The application SHALL register with the system's media controls only while a
score is open and **Respond to media keys** is on. The setting SHALL default to
on. An instance started with `--test-control` SHALL NOT register.

#### Scenario: No score open
- **WHEN** no score is open and play/pause is pressed while another player runs
- **THEN** Practice Takes does not take the key

#### Scenario: Turned off
- **WHEN** the setting is turned off with a score open
- **THEN** the application leaves the system's media controls at once

### Requirement: Media keys are optional to the system
When the system's media controls cannot be reached, the application SHALL work
without them and SHALL log the reason once.

#### Scenario: No session bus
- **WHEN** the application starts on Linux with no D-Bus session
- **THEN** it starts normally, and only the media keys are missing
