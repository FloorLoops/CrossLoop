# CrossLoop 0.9.0-rc.8 reader guide

## Before updating

Use the **X4 Pro** Wi-Fi update only after the versioned release and signed testing feed have been verified. Confirm the exact device and installed version in **Settings → System → About**. Keep the reader charged. Keep a known-good recovery backup plus a copy of books, settings and reading progress. Stop if you lack a recovery route or the model is uncertain.

1. On an X4 Pro already using the CrossLoop testing feed, open **Settings → System → Check for Updates**. Join Wi-Fi if asked.
2. Confirm only the intended newer version. If it is missing or verification fails, leave the current installation in place. See [wireless updates](OTA.md).
3. After the restart, check **About** for **CrossLoop 0.9.0-rc.8**. Reopen the last book and check position, font, bookmarks and pins. If the reader restarts unexpectedly, record the last screen, the steps, battery level and version. Keep any crash record private.

**X3 has a separate application.** A dedicated CrossLoop X3 testing build can check its own channel. A stock or combined-model updater needs separate verification before its first transition. Never interchange the two files. A standard X4 is a different model.

## What to try

From Home, open **Apps & Today**. On X3, use the physical controls and confirm the tab row to move between tabs. On X4 Pro, try both keys and touch. Check Back, scrolling, each orientation and sleep/wake. One press should trigger one action.

| Tab | Expected behavior |
|---|---|
| Read | Resume a book, browse Library, open Pinned books, Read Later and Word Bank, then check reading statistics. Hold a book in Library to pin it. Press Confirm to open. Hold the row or hold Confirm for a second to review removal. Removing a pin leaves the book untouched. |
| Today | Set a reading goal from 5 to 120 minutes. Check the daily estimate with the clock set. Open TickTick, the calendar and weather. Use a disposable task for any completion test. Keep account details on the reader. |
| Explore | Open Saved pages, News feeds and sleep-image import. The general browser, web search and link navigation are absent. Library and catalogue search remain available. |
| Device | Open settings and file transfer. Confirm a supported transfer choice actually opens its mode. Check the clock where available and view device health. A retained crash record can be from an older version. |

## Keeping a feed article

Open a supported feed article once with Wi-Fi available. Leave the article, disconnect Wi-Fi and reopen it in **Explore → Saved pages**. Select **Save a copy to Read Later** to create a text file in /WebPages. Older link numbers can remain visible as plain text. There is no web address field.

New downloads stop at 32 saved articles. Older cards can contain more. Use **Next Page** and the previous-page control or Back to see them in groups of 32. A primary file and its backup share one row. One download is limited to 512 KiB and extracted text to 256 KiB. The in-app reader indexes up to 1,024 screens. Use a text export for longer material. Check that cancelling a download or losing Wi-Fi leaves existing saved articles readable. Some websites require scripts or logins and cannot supply usable article text.

Pinned books and old saved addresses share a separate 32-entry list. Older addresses appear under **Archived addresses** when present. Review removal prompts with disposable data. Cancelling should preserve the entry. Removing an archived address leaves its offline article intact. On a full list, free a slot before adding another pin.

## Check the rest on each reader

- Give two books different per-book text settings. Restart and verify both. Edit title, genre and series in the local library, check search and verify the original book file stays unchanged.
- Test a bookmark, a dictionary lookup, a Word Bank save and the reading goal. Check a daily card after a local date change. Setting the clock matters for statistics and rotation.
- Check image preview, a previous sleep cover after cancelling a replacement, and repeated short and long sleeps. On X4 Pro also test the frontlight timeout with the light initially on and off. X3 has no matching light.
- Check a read-only calendar and cached weather offline. Verify a failed refresh preserves the previous data. Reopen a task list after a network failure before deciding whether to retry any change.
- On X3 especially, alternate between Library, a long article and device health. Watch for freezing, disappearing entries or restarts. Record the exact steps, model and version if any check fails.

Signing, a successful build and host tests cannot establish physical behavior, power-loss recovery or the cause of an earlier restart. These checks require a reader.
