# KallistiOS network fixes

By **Cypress** (github.com/cypressru), from [POPSurf](https://github.com/cypressru/POPSurf)
(`dc99/kos-patches`, 0BSD) and used with his permission. His README there explains each one.

The GitHub build applies these to the KallistiOS inside `kazade/dreamcast-sdk` and rebuilds it.
02, 03 and 04 are his files unchanged. 01 is his patch moved to our slightly older KallistiOS (May 2026):

- Kept: TCP resend timer, TCP window start values, modem DSP timeout (console freeze), keyboard attach.
- Left out: the BBA send fix (that bug came with a later KallistiOS), the poll() change (needs newer code),
  and the disc-reading change (not network).

By DC99:
- 05: `poll()` and the network thread could lock each other up for good when a packet arrived at the wrong moment.
- 06: new thread stacks are filled with a pattern, so the debug screen can show how close any of them came to overflowing.
- 07: a lost "who has this address?" is asked again after 1 second instead of 5. Connections with a shorter time limit
  than that could never survive losing it.
