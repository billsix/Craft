;; -*- lexical-binding: t; -*-
(package-initialize)
;; Byte-compile each vendored package that has no .elc yet, through package.el's own
;; compile (package-recompile), the same path package-install uses. The .elc land in
;; the bind-mounted elpa/ and persist, so later starts find them and compile nothing;
;; a package whose files cannot all compile (compat's compat-2x.el backports on a
;; newer Emacs) still gets its other .elc and is not retried on every start.
(dolist (entry package-alist)
  (let ((desc (cadr entry)))
    (unless (directory-files-recursively (package-desc-dir desc) "\\.elc\\'")
      (with-demoted-errors "Error while compiling: %S"
        (package-recompile desc)))))

(load-file "~/.emacs.d/helm.el")
(load-file "~/.emacs.d/preferences.el")

;; theme
(load-theme 'modus-vivendi t)
;(load-theme 'material t)
;(load-theme 'dracula t)
;(load-theme 'monokai t)
;(load-theme 'zenburn t)

(global-auto-revert-mode)
(setq auto-revert-avoid-polling t)

;; Disable eglot hooks for python-mode
(remove-hook 'python-mode-hook 'eglot-ensure)

(require 'lsp-mode)

(setq lsp-auto-guess-root nil)

(defun my-lsp-root (&rest _)
  "/craft/")

(advice-add 'lsp--calculate-root :override #'my-lsp-root)

(add-hook 'prog-mode-hook #'lsp-deferred)

;; Show parameter names (and other inlay hints) at call sites.
(setq lsp-inlay-hint-enable t)
;; rust-analyzer: lsp-mode sends parameterHints false unless this is set.
(setq lsp-rust-analyzer-display-parameter-hints t)


;; LSP setup
(use-package lsp-mode
  :hook ((c-mode c++-mode) . lsp)
  :commands lsp
  :init
  (setq lsp-clients-clangd-executable "clangd"
        ;; Craft's Meson build writes compile_commands.json to builddir/ (run
        ;; `make build`); clangd's auto-search only checks ./ and build/.
        lsp-clients-clangd-args '("--compile-commands-dir=/craft/builddir")
        lsp-enable-snippet nil
        lsp-prefer-capf t))

(use-package lsp-ui :commands lsp-ui-mode)

(use-package company
  :hook (after-init . global-company-mode)
  :config
  (setq company-minimum-prefix-length 1
        company-idle-delay 0.0))

(use-package clang-format
  :after cc-mode               ; c-mode-base-map is defined by cc-mode; wait for it
  :bind (:map c-mode-base-map
              ("C-c f" . clang-format-buffer)))
