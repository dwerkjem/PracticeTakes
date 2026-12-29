## ADDED Requirements

### Requirement: The media-keys setting travels with the practice settings
A `.ptsettings` bundle SHALL carry **Respond to media keys**. Importing a bundle
written before the setting existed SHALL leave it as it is on this computer.

#### Scenario: An older bundle
- **WHEN** a bundle without the setting is imported
- **THEN** whether the application responds to media keys does not change
