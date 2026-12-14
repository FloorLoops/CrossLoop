# CrossLoop for Xteink X3 and X4 Pro

The 0.9.0-rc.8 testing candidate brings Apps & Today to both readers. It retains dedicated Wi-Fi services, reading tools and previously saved pages. General web browsing, web search and link navigation are deferred. CrossLoop is an independent downstream build of CrossPoint.

- [Reader guide and hands-on checks](personal_features/RC8-TESTING.md)
- [Signed wireless updates and recovery](personal_features/OTA.md)
- [Building the two applications](FORK.md)
- [Feature history](personal_features/FEATURES.md) and [optional offline content](personal_features/README.md)
- [Upstream documentation](UPSTREAM-README.md)

## Updating an X4 Pro

Wait for the signed version to appear in **Settings → System → Check for Updates** on an X4 Pro already running a compatible CrossLoop testing build. Verify the offer before confirming. There is no background installation. An application file on a PC does not make the update available over Wi-Fi.

The standard X4 and the X4 Pro use different chips. This release targets X4 Pro and dedicated X3 only. Each application has a separate board identifier, signature and download. A stock X3 requires a separate compatibility check before its first installation. Additional artwork, dictionaries and personal data are separate from firmware updates.

The source includes the upstream license, notices and the pinned FreeInk SDK. Private credentials and signing material belong outside this tree.
