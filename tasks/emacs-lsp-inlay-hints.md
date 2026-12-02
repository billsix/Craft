# Emacs: show parameter names with LSP inlay hints

**Status:** ready — no open questions
**Priority:** 3
**Difficulty:** 1
**Created:** 2026-12-02 (William Emerison Six <billsix@gmail.com>)

## BLUF

Add the two inlay-hint lines the cross-project Emacs contract now requires (github.com/billsix/runClaudeInContainer `tasks/reference/emacs-container-contract.md`, the language
block) to this repo's lsp-mode config(s), so call sites show parameter names. Done means each file
below sets `lsp-inlay-hint-enable` and `lsp-rust-analyzer-display-parameter-hints` and still parses.

## Context

- Request (William Emerison Six <billsix@gmail.com>, 2026-12-02): enable lsp-inlay-hints in every
  project that vendors an Emacs config. Fan-out record: github.com/billsix/runClaudeInContainer
  `tasks/emacs-lsp-inlay-hints-per-project.md`.
- Config files with lsp-mode in github.com/billsix/Craft:

- `entrypoint/dotfiles/.emacs.d/init.el`

