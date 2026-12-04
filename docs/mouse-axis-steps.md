# Finer mouse axis steps

1. Build the client and the server from this branch.
2. Start both. Optionally start the client with `+rawMouse 1`.
3. Set a low mouse sensitivity and move the mouse slowly. The view follows every small movement.

Limits:

- Retail clients, retail servers and other builds misread all six player input axes. There is no
  version check.
- Demos recorded with other builds replay with wrong input values.
- One axis is limited to about +-16 units per input frame (retail: about +-327).
