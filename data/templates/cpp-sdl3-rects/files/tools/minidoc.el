;;; minidoc.el --- Tiny comment-based docs for C and C++  -*- lexical-binding: t; -*-

;; Version: 0.1.0
;; Package-Requires: ((emacs "27.1"))
;; Keywords: c, tools, docs

;;; Commentary:

;; Write a plain comment right above a declaration:
;;
;;     // (int operator, int first, int second)
;;     // it uses the operator between the 2 numbers
;;     int dac(int o, int f, int s);
;;
;;     // name of the thing
;;     std::string thing_name;
;;
;; With `minidoc-mode' on, whenever the cursor is on a line that uses
;; `dac' or `thing_name', the comment is shown above that line (as an
;; overlay, the buffer is not modified) and/or in the echo area.
;; Overloads are all shown, the ones matching the number of arguments
;; of the call first.  Only declarations that have such a comment are
;; indexed.  `minidoc-export' writes everything to a Markdown file.
;;
;; See README.md for installation, usage and internals.

;;; Code:

(require 'cl-lib)
(require 'subr-x)

;;;; Options

(defgroup minidoc nil
  "Tiny comment-based documentation for C and C++."
  :group 'tools
  :prefix "minidoc-")

(defcustom minidoc-display-style 'overlay
  "Where the documentation is shown.
`overlay' shows it above the current line, `echo' in the echo
area, `both' in both places."
  :type '(choice (const overlay) (const echo) (const both)))

(defcustom minidoc-idle-delay 0.25
  "Seconds of idle time before the documentation is shown."
  :type 'number)

(defcustom minidoc-extensions
  '("h" "hpp" "hh" "hxx" "h++" "inl" "ipp" "tpp" "c" "cpp" "cc" "cxx" "c++")
  "File extensions that are scanned for documented declarations."
  :type '(repeat string))

(defcustom minidoc-header-extensions '("h" "hpp" "hh" "hxx" "h++")
  "Extensions considered headers (preferred when removing duplicates)."
  :type '(repeat string))

(defcustom minidoc-root-markers
  '(".minidoc" ".git" ".projectile" "compile_commands.json"
    "CMakeLists.txt" "Makefile" "meson.build")
  "Files or directories that mark the root of a project.
They are tried in order; the first one found in a parent directory
wins.  An empty file named `.minidoc' is the easiest way to force a
root.  Without any marker only the directory of the current file
is scanned (not its sub-directories)."
  :type '(repeat string))

(defcustom minidoc-root nil
  "If non-nil, the project root directory, overriding the markers.
Handy as a directory-local variable."
  :type '(choice (const nil) directory)
  :safe #'stringp)

(defcustom minidoc-ignored-directories
  '("build" "cmake-build-debug" "cmake-build-release" "node_modules"
    "third_party" "vendor" "external" "_deps")
  "Directory names that are never scanned.  Hidden directories never are."
  :type '(repeat string))

(defcustom minidoc-max-files 5000
  "Maximum number of files scanned in one project."
  :type 'integer)

(defcustom minidoc-index-locals nil
  "If non-nil, also index commented declarations inside function bodies.
By default only declarations at file, namespace and class scope
are indexed, so a commented local variable or a commented call is
never mistaken for documentation."
  :type 'boolean)

(defcustom minidoc-max-overloads 5
  "Maximum number of entries shown at once for one name."
  :type 'integer)

(defcustom minidoc-show-location t
  "If non-nil, show file:line next to each signature."
  :type 'boolean)

(defcustom minidoc-match-indicator "> "
  "Prefix of the overloads matching the argument count of the call."
  :type 'string)

(defcustom minidoc-export-file "MINIDOC.md"
  "Default name (relative to the project root) of the exported file."
  :type 'string)

(defface minidoc-signature-face
  '((t :inherit font-lock-function-name-face :slant normal))
  "Face of the signature line.")

(defface minidoc-doc-face
  '((t :inherit font-lock-doc-face))
  "Face of the documentation text.")

(defface minidoc-dim-face
  '((t :inherit shadow))
  "Face of locations and of overloads that do not match the call.")

;;;; Data

(cl-defstruct minidoc-entry
  name     ; unqualified name, the key in the index
  qual     ; qualifier such as "Foo::" or ""
  kind     ; `function' or `variable'
  sig      ; text shown: full signature, or "type name" for variables
  type     ; return type / variable type
  params   ; text between the parentheses (functions)
  min max  ; accepted number of arguments; MAX nil means variadic
  doc      ; list of comment lines
  file     ; absolute file name
  line)    ; line of the declaration

(cl-defstruct minidoc-project
  root       ; absolute directory, with trailing slash
  recursive  ; non-nil if sub-directories are scanned
  (table (make-hash-table :test 'equal))) ; name -> list of entries

(defvar minidoc--projects (make-hash-table :test 'equal)
  "Map from root directory to `minidoc-project'.")

(defvar-local minidoc--root-cache nil
  "Cons (ROOT . RECURSIVE) for the current buffer.")

;;;; Parser

(defconst minidoc--head-limit 1500
  "Maximum length of a declaration head.")

(defconst minidoc--skip-regexp
  (concat "#\\|"
          (regexp-opt '("if" "else" "for" "while" "do" "switch" "case"
                        "default" "return" "goto" "break" "continue"
                        "throw" "try" "catch" "delete" "new" "using"
                        "typedef" "namespace" "public" "private"
                        "protected" "static_assert" "co_return"
                        "co_await" "co_yield")
                      'symbols))
  "What a documented declaration can not start with.")

(defconst minidoc--specifier-regexp
  (concat "\\[\\[[^]]*\\]\\]\\|"
          (regexp-opt '("static" "inline" "virtual" "explicit" "constexpr"
                        "consteval" "constinit" "extern" "friend" "typename"
                        "mutable" "thread_local" "register")
                      'symbols))
  "Specifiers that are not a type by themselves.")

(defconst minidoc--type-regexp "\\`[A-Za-z_[][][A-Za-z0-9_:<>,*&() ]*\\'"
  "What a (return) type may look like.")

(defvar minidoc--syntax-table
  (let ((st (make-syntax-table)))
    (modify-syntax-entry ?/ ". 124b" st)
    (modify-syntax-entry ?* ". 23" st)
    (modify-syntax-entry ?\n "> b" st)
    (modify-syntax-entry ?_ "_" st)
    (modify-syntax-entry ?' "." st)
    (modify-syntax-entry ?< "." st)
    (modify-syntax-entry ?> "." st)
    st)
  "Minimal C/C++ syntax table used while scanning files.")

(defun minidoc--squeeze (s)
  "Collapse all whitespace of S and trim it."
  (string-trim (replace-regexp-in-string "[ \t\n\r]+" " " s)))

(defun minidoc--split-top (s)
  "Split S at commas that are not nested in brackets."
  (let ((depth 0) (beg 0) (i 0) (n (length s)) out)
    (while (< i n)
      (let ((c (aref s i)))
        (cond ((memq c '(?\( ?\[ ?{ ?<)) (cl-incf depth))
              ((and (eq c ?>) (> i 0) (eq (aref s (1- i)) ?-)))
              ((memq c '(?\) ?\] ?} ?>)) (cl-decf depth))
              ((and (eq c ?,) (<= depth 0))
               (push (substring s beg i) out)
               (setq beg (1+ i)))))
      (cl-incf i))
    (push (substring s beg) out)
    (mapcar #'string-trim (nreverse out))))

(defun minidoc--arity (params)
  "Return (MIN . MAX) arguments accepted by the parameter list PARAMS.
MAX is nil for variadic functions."
  (if (member params '("" "void"))
      (cons 0 0)
    (let ((min 0) (max 0) variadic)
      (dolist (p (minidoc--split-top params))
        (cond ((string-match-p "\\.\\.\\." p) (setq variadic t))
              ((string-match-p "=" p) (cl-incf max))
              (t (cl-incf min) (cl-incf max))))
      (cons min (and (not variadic) max)))))

(defun minidoc--skip-angles ()
  "With point at `<', move after the matching `>'."
  (let ((depth 0) (limit (min (point-max) (+ (point) minidoc--head-limit)))
        done)
    (while (and (not done) (< (point) limit))
      (pcase (char-after)
        (?< (cl-incf depth))
        (?> (cl-decf depth) (when (zerop depth) (setq done t))))
      (forward-char))))

(defun minidoc--read-head ()
  "Scan the declaration head starting at point.
The head ends at the first top-level `;', `{' or `='.  Return
\(OPEN CLOSE END TERM): the positions of the first top-level
parenthesis pair (or nil), the end of the head and the character
that ended it.  Return nil if no end was found."
  (let ((limit (min (point-max) (+ (point) minidoc--head-limit)))
        (paren 0) (angle 0) open close term)
    (while (and (not term) (< (point) limit))
      (let ((c (char-after)) (moved nil))
        (cond
         ((and (eq c ?/) (memq (char-after (1+ (point))) '(?/ ?*)))
          (setq moved (forward-comment 1)))
         ((eq c ?\")
          (setq moved (condition-case nil (progn (forward-sexp) t)
                        (error nil))))
         ((memq c '(?\( ?\[))
          (when (and (eq c ?\() (zerop paren) (zerop angle) (not open))
            (setq open (point)))
          (cl-incf paren))
         ((memq c '(?\) ?\]))
          (cl-decf paren)
          (when (and (eq c ?\)) (zerop paren) open (not close))
            (setq close (point))))
         ((and (eq c ?<) (zerop paren)
               (not (looking-back "operator\\s-*<?" (- (point) 12))))
          (cl-incf angle))
         ((and (eq c ?>) (zerop paren) (> angle 0)
               (not (eq (char-before) ?-)))
          (cl-decf angle))
         ((and (<= paren 0) (memq c '(?\; ?{)))
          (setq term c))
         ((and (<= paren 0) (zerop angle) (eq c ?=))
          (setq term c)))
        (unless (or term moved) (forward-char))))
    (and term (list open close (point) term))))

(defun minidoc--parse-function (start dstart open close end cls)
  "Build a function entry from the head between START and END.
DSTART is START after any template prefix, OPEN and CLOSE delimit
the parameter list, CLS is the enclosing class name or t."
  (let ((pre (minidoc--squeeze (buffer-substring-no-properties dstart open))))
    (when (and (not (string-match-p "\\_<operator\\_>" pre))
               (string-match
                (concat "\\(\\(?:[A-Za-z_][A-Za-z0-9_]*\\(?:<[^<>]*>\\)?::\\)*\\)"
                        "\\(~?[A-Za-z_][A-Za-z0-9_]*\\)\\'")
                pre))
      (let* ((qual (match-string 1 pre))
             (name (match-string 2 pre))
             (ret (string-trim (substring pre 0 (match-beginning 0))))
             (core (minidoc--squeeze
                    (replace-regexp-in-string minidoc--specifier-regexp "" ret))))
        (when (if (string-empty-p core)
                  ;; No return type: only constructors and destructors.
                  (or (string-prefix-p "~" name)
                      (equal cls name)
                      (string-suffix-p (concat name "::") qual))
                (string-match-p minidoc--type-regexp core))
          (let* ((params (minidoc--squeeze
                          (buffer-substring-no-properties (1+ open) close)))
                 (arity (minidoc--arity params))
                 (trail (minidoc--squeeze
                         (buffer-substring-no-properties (1+ close) end)))
                 ;; Drop a constructor initializer list.
                 (trail (if (string-match
                             "\\(?:\\`\\|[^:]\\)\\(:\\)\\(?:[^:]\\|\\'\\)" trail)
                            (string-trim (substring trail 0 (match-beginning 1)))
                          trail)))
            (make-minidoc-entry
             :name name :qual qual :kind 'function :type ret :params params
             :min (car arity) :max (cdr arity)
             :sig (concat (minidoc--squeeze
                           (buffer-substring-no-properties start (1+ close)))
                          (if (string-empty-p trail) "" (concat " " trail))))))))))

(defun minidoc--parse-variable (dstart end)
  "Build a variable entry from the head between DSTART and END."
  (let* ((text (minidoc--squeeze (buffer-substring-no-properties dstart end)))
         ;; `int a, b;' documents `a' only.
         (text (car (minidoc--split-top text)))
         ;; Bit-fields.
         (text (replace-regexp-in-string "\\s-*:\\s-*[0-9]+\\'" "" text)))
    (when (string-match
           (concat "\\`\\(.*[^A-Za-z0-9_]\\)\\([A-Za-z_][A-Za-z0-9_]*\\)"
                   "\\s-*\\(\\(?:\\[[^]]*\\]\\s-*\\)*\\)\\'")
           text)
      (let ((type (string-trim (match-string 1 text)))
            (name (match-string 2 text))
            (array (string-trim (match-string 3 text)))
            (qual ""))
        ;; `int Foo::count' -> type "int", qualifier "Foo::".
        (when (string-match
               "\\`\\(.*[ *&]\\)\\(\\(?:[A-Za-z_][A-Za-z0-9_]*::\\)+\\)\\'" type)
          (setq qual (match-string 2 type)
                type (string-trim (match-string 1 type))))
        (when (and (string-match-p minidoc--type-regexp type)
                   (not (string-empty-p
                         (minidoc--squeeze
                          (replace-regexp-in-string
                           minidoc--specifier-regexp "" type)))))
          (make-minidoc-entry
           :name name :qual qual :kind 'variable
           :type (concat type array)
           :sig (concat type " " qual name array)))))))

(defun minidoc--parse-decl (cls)
  "Parse the declaration at point; return a `minidoc-entry' or nil.
CLS is the name of the enclosing class, or t."
  (let ((start (point)))
    (when (looking-at "template\\s-*<")
      (goto-char (1- (match-end 0)))
      (minidoc--skip-angles)
      (skip-chars-forward " \t\n"))
    (unless (looking-at minidoc--skip-regexp)
      (let* ((dstart (point))
             (tagged (looking-at "\\(?:class\\|struct\\|union\\|enum\\)\\_>"))
             (head (minidoc--read-head)))
        (pcase head
          (`(,open ,close ,end ,term)
           (cond
            ((and open close)
             (minidoc--parse-function start dstart open close end cls))
            (open nil)
            ;; A type definition or forward declaration, not a variable.
            ((and tagged
                  (or (eq term ?{)
                      (string-match-p
                       "\\`[a-z]+\\(?: class\\| struct\\)? [A-Za-z0-9_:]+\\'"
                       (minidoc--squeeze
                        (buffer-substring-no-properties dstart end)))))
             nil)
            (t (minidoc--parse-variable dstart end)))))))))

(defun minidoc--scope (pos)
  "Return non-nil if a declaration at POS may be indexed.
That is, when POS is at file, namespace or class scope.  The
value is the name of the innermost class, or t."
  (let ((result t))
    (dolist (o (nth 9 (save-excursion (syntax-ppss pos))))
      (when result
        (if (not (eq (char-after o) ?{))
            (setq result nil)
          (let ((hdr (save-excursion
                       (goto-char o)
                       (buffer-substring-no-properties
                        (if (re-search-backward "[;{}]" (max (point-min)
                                                              (- o 400)) t)
                            (1+ (point))
                          (max (point-min) (- o 400)))
                        o))))
            (cond
             ((string-match-p ")" hdr) (setq result nil)) ; function body
             ((string-match
               (concat "\\_<\\(?:class\\|struct\\|union\\)\\_>"
                       "\\(?:\\s-+\\([A-Za-z_][A-Za-z0-9_]*\\)\\)?")
               hdr)
              (setq result (or (match-string 1 hdr) t)))
             ((string-match-p "\\_<\\(?:namespace\\|extern\\)\\_>" hdr)
              (setq result t))
             (t (setq result nil)))))))
    result))

(defun minidoc--clean-doc (lines)
  "Remove decoration and blank edges from the comment LINES."
  (let ((lines (cl-remove-if (lambda (l) (string-match-p "\\`[-=*/#~_+ \t]\\{4,\\}\\'" l))
                             (mapcar #'string-trim-right lines))))
    (while (and lines (string-empty-p (car lines))) (pop lines))
    (setq lines (nreverse lines))
    (while (and lines (string-empty-p (car lines))) (pop lines))
    (nreverse lines)))

(defun minidoc--block-lines (text)
  "Return the lines of the /* ... */ comment TEXT."
  (let ((body (substring text 2 -2)))
    (mapcar (lambda (l)
              (replace-regexp-in-string "\\`[ \t]*\\(?:[*!]+[ \t]?\\)?" "" l))
            (split-string body "\n"))))

(defun minidoc--scan-buffer (file)
  "Return the entries documented in the current buffer, visiting FILE.
The buffer is a scratch copy: its syntax table is replaced."
  (set-syntax-table minidoc--syntax-table)
  (setq-local parse-sexp-lookup-properties t)
  (setq-local parse-sexp-ignore-comments t)
  (let ((case-fold-search nil) entries)
    ;; Neutralise character literals such as '{' or '"'.
    (goto-char (point-min))
    (while (re-search-forward "'\\(\\\\?[][(){}\"]\\)'" nil t)
      (put-text-property (match-beginning 1) (match-end 1) 'syntax-table '(1)))
    (goto-char (point-min))
    (while (re-search-forward "^[ \t]*\\(//\\|/\\*\\)" nil t)
      (let* ((cbeg (match-beginning 1))
             (block (eq (char-after (1+ cbeg)) ?*))
             (pp (save-excursion (syntax-ppss cbeg)))
             lines found)
        (cond
         ((or (nth 3 pp) (nth 4 pp)) (forward-line 1)) ; in a string/comment
         (block
          (goto-char cbeg)
          (if (and (search-forward "*/" nil t) (looking-at "[ \t]*$"))
              (progn
                (setq lines (minidoc--block-lines
                             (buffer-substring-no-properties cbeg (point)))
                      found t)
                (forward-line 1))
            (forward-line 1)))
         (t
          (beginning-of-line)
          (while (and (not (eobp))
                      (looking-at "[ \t]*//+[!<]* ?\\(.*\\)$"))
            (push (match-string-no-properties 1) lines)
            (forward-line 1))
          (setq lines (nreverse lines) found t)))
        (setq lines (and found (minidoc--clean-doc lines)))
        (when (and lines (not (eobp)) (not (looking-at "[ \t]*$")))
          (skip-chars-forward " \t")
          (let* ((pos (point))
                 (scope (if minidoc-index-locals
                            (or (minidoc--scope pos) t)
                          (minidoc--scope pos)))
                 (entry (and scope (minidoc--parse-decl scope))))
            (when entry
              (setf (minidoc-entry-doc entry) lines
                    (minidoc-entry-file entry) file
                    (minidoc-entry-line entry) (line-number-at-pos pos))
              (push entry entries))
            (when (< (point) pos) (goto-char pos))))))
    (nreverse entries)))

(defun minidoc--scan-file (file)
  "Return the entries documented in FILE."
  (with-temp-buffer
    (insert-file-contents file)
    (minidoc--scan-buffer file)))

;;;; Index

(defun minidoc--source-file-p (file)
  "Non-nil if FILE has one of `minidoc-extensions'."
  (and file (member (file-name-extension file) minidoc-extensions)))

(defun minidoc--root ()
  "Return (ROOT . RECURSIVE) for the current buffer."
  (or minidoc--root-cache
      (setq minidoc--root-cache
            (let ((dir (expand-file-name default-directory)))
              (or (and minidoc-root
                       (cons (file-name-as-directory
                              (expand-file-name minidoc-root))
                             t))
                  (cl-some
                   (lambda (marker)
                     (let ((d (locate-dominating-file dir marker)))
                       (and d (cons (file-name-as-directory
                                     (expand-file-name d))
                                    t))))
                   minidoc-root-markers)
                  (cons (file-name-as-directory dir) nil))))))

(defun minidoc--files (root recursive)
  "List the source files under ROOT, in sub-directories if RECURSIVE."
  (let* ((re (concat "\\." (regexp-opt minidoc-extensions) "\\'"))
         (case-fold-search nil)
         (files
          (if recursive
              (directory-files-recursively
               root re nil
               (lambda (dir)
                 (let ((name (file-name-nondirectory
                              (directory-file-name dir))))
                   (not (or (string-prefix-p "." name)
                            (member name minidoc-ignored-directories))))))
            (directory-files root t re))))
    (when (> (length files) minidoc-max-files)
      (message "minidoc: %d files, only scanning the first %d"
               (length files) minidoc-max-files)
      (setq files (cl-subseq files 0 minidoc-max-files)))
    files))

(defun minidoc--add-file (project file)
  "Scan FILE and add its entries to PROJECT."
  (let ((table (minidoc-project-table project)))
    (dolist (e (condition-case err (minidoc--scan-file file)
                 (error (message "minidoc: cannot scan %s: %s" file
                                 (error-message-string err))
                        nil)))
      (puthash (minidoc-entry-name e)
               (append (gethash (minidoc-entry-name e) table) (list e))
               table))))

(defun minidoc--remove-file (project file)
  "Remove the entries of FILE from PROJECT."
  (let ((table (minidoc-project-table project)) updates)
    (maphash (lambda (name entries)
               (when (cl-some (lambda (e) (equal (minidoc-entry-file e) file))
                              entries)
                 (push (cons name
                             (cl-remove-if
                              (lambda (e) (equal (minidoc-entry-file e) file))
                              entries))
                       updates)))
             table)
    (dolist (u updates)
      (if (cdr u) (puthash (car u) (cdr u) table) (remhash (car u) table)))))

(defun minidoc--scan-project (root recursive)
  "Scan ROOT from scratch and register the resulting project."
  (let ((project (make-minidoc-project :root root :recursive recursive)))
    (dolist (file (minidoc--files root recursive))
      (minidoc--add-file project file))
    (puthash root project minidoc--projects)
    project))

(defun minidoc--project ()
  "Return the project of the current buffer, scanning it if needed."
  (let ((root (minidoc--root)))
    (or (gethash (car root) minidoc--projects)
        (minidoc--scan-project (car root) (cdr root)))))

(defun minidoc--lookup (name)
  "Return the entries documenting NAME in the current project."
  (gethash name (minidoc-project-table (minidoc--project))))

(defun minidoc--all-entries (project)
  "Return every entry of PROJECT."
  (let (all)
    (maphash (lambda (_ entries) (setq all (append entries all)))
             (minidoc-project-table project))
    all))

(defun minidoc--after-save ()
  "Re-index the file that was just saved."
  (when (minidoc--source-file-p buffer-file-name)
    (let ((project (gethash (car (minidoc--root)) minidoc--projects))
          (file (expand-file-name buffer-file-name)))
      (when project
        (minidoc--remove-file project file)
        (minidoc--add-file project file)))))

;;;; What is at point

(defun minidoc--count-args (open)
  "Count the arguments of the call whose parenthesis is at OPEN."
  (save-excursion
    (let* ((close (ignore-errors (scan-lists open 1 0)))
           (end (if close
                    (1- close)
                  (progn (goto-char open) (line-end-position))))
           (commas 0) any)
      (goto-char (1+ open))
      (while (< (point) end)
        (skip-chars-forward " \t\n" end)
        (when (< (point) end)
          (let ((c (char-after)))
            (cond
             ((eq c ?,) (cl-incf commas) (forward-char))
             ((memq (char-syntax c) '(?\( ?\"))
              (setq any t)
              (condition-case nil (forward-sexp) (error (goto-char end))))
             (t (setq any t) (forward-char))))))
      (if any (1+ commas) 0))))

(defun minidoc--call-nargs (pos)
  "If a `(' follows POS, return the number of arguments of that call."
  (save-excursion
    (goto-char pos)
    (skip-chars-forward " \t")
    (and (eq (char-after) ?\() (minidoc--count-args (point)))))

(defun minidoc--context-at-point ()
  "Context for the symbol under the cursor."
  (let ((bounds (bounds-of-thing-at-point 'symbol)))
    (when bounds
      (let ((name (buffer-substring-no-properties (car bounds) (cdr bounds))))
        (and (minidoc--lookup name)
             (cons name (minidoc--call-nargs (cdr bounds))))))))

(defun minidoc--context-enclosing ()
  "Context for the innermost documented call around the cursor."
  (let (found)
    (dolist (open (reverse (nth 9 (syntax-ppss))))
      (when (and (not found) (eq (char-after open) ?\())
        (let ((name (save-excursion
                      (goto-char open)
                      (skip-chars-backward " \t\n")
                      (let ((e (point)))
                        (skip-chars-backward "A-Za-z0-9_")
                        (buffer-substring-no-properties (point) e)))))
          (when (and (not (string-empty-p name))
                     (cl-some (lambda (e) (eq (minidoc-entry-kind e) 'function))
                              (minidoc--lookup name)))
            (setq found (cons name (minidoc--count-args open)))))))
    found))

(defun minidoc--context-on-line ()
  "Context for the first documented name on the current line."
  (save-excursion
    (let ((eol (line-end-position)) (case-fold-search nil) found)
      (beginning-of-line)
      (while (and (not found)
                  (re-search-forward "\\_<[A-Za-z_][A-Za-z0-9_]*\\_>" eol t))
        (let ((name (match-string-no-properties 0)) (end (match-end 0)))
          (when (and (not (nth 8 (save-excursion (syntax-ppss))))
                     (minidoc--lookup name))
            (setq found (cons name (minidoc--call-nargs end))))))
      found)))

(defun minidoc--context ()
  "Return (NAME . NARGS) for what should be documented at point, or nil.
NARGS is nil when NAME is not followed by an argument list.  The
symbol under the cursor wins, then the call the cursor is inside
of, then the first documented name on the line."
  (unless (nth 4 (syntax-ppss))
    (or (minidoc--context-at-point)
        (minidoc--context-enclosing)
        (minidoc--context-on-line))))

(defun minidoc--arity-match-p (entry nargs)
  "Non-nil if ENTRY is a function accepting NARGS arguments."
  (and nargs
       (eq (minidoc-entry-kind entry) 'function)
       (>= nargs (minidoc-entry-min entry))
       (or (null (minidoc-entry-max entry))
           (<= nargs (minidoc-entry-max entry)))))

(defun minidoc--header-p (entry)
  "Non-nil if ENTRY comes from a header file."
  (member (file-name-extension (minidoc-entry-file entry))
          minidoc-header-extensions))

(defun minidoc--select (name nargs)
  "Return the entries to show for NAME called with NARGS arguments.
The declaration on the current line is left out, a declaration
and its definition carrying the same comment are merged, and the
overloads matching NARGS come first."
  (let* ((file (and buffer-file-name (expand-file-name buffer-file-name)))
         (line (line-number-at-pos))
         (entries (cl-remove-if
                   (lambda (e) (and (equal (minidoc-entry-file e) file)
                                    (eql (minidoc-entry-line e) line)))
                   (minidoc--lookup name)))
         ;; Headers first, so that they win over definitions.
         (entries (append (cl-remove-if-not #'minidoc--header-p entries)
                          (cl-remove-if #'minidoc--header-p entries)))
         (entries (cl-remove-duplicates
                   entries :from-end t
                   :test (lambda (a b)
                           (and (eq (minidoc-entry-kind a) (minidoc-entry-kind b))
                                (eql (minidoc-entry-min a) (minidoc-entry-min b))
                                (eql (minidoc-entry-max a) (minidoc-entry-max b))
                                (equal (minidoc-entry-doc a)
                                       (minidoc-entry-doc b)))))))
    (append (cl-remove-if-not (lambda (e) (minidoc--arity-match-p e nargs)) entries)
            (cl-remove-if (lambda (e) (minidoc--arity-match-p e nargs)) entries))))

;;;; Display

(defvar-local minidoc--overlay nil)
(defvar-local minidoc--shown nil
  "Key describing what the overlay currently shows.")
(defvar minidoc--timer nil)

(defun minidoc--location (entry)
  "Return \"file:line\" for ENTRY, relative to the project root."
  (format "%s:%d"
          (file-relative-name (minidoc-entry-file entry) (car (minidoc--root)))
          (minidoc-entry-line entry)))

(defun minidoc--format (entries nargs)
  "Return the lines documenting ENTRIES for a call with NARGS arguments."
  (let* ((total (length entries))
         (shown (cl-subseq entries 0 (min total minidoc-max-overloads)))
         (several (> total 1))
         (any-match (cl-some (lambda (e) (minidoc--arity-match-p e nargs)) shown))
         lines)
    (dolist (e shown)
      (let* ((match (minidoc--arity-match-p e nargs))
             (dim (and several any-match (not match)))
             (prefix (cond ((not (and several any-match)) "")
                           (match minidoc-match-indicator)
                           (t (make-string (length minidoc-match-indicator) ?\s)))))
        (push (concat
               (propertize (concat prefix (minidoc-entry-sig e))
                           'face (if dim 'minidoc-dim-face 'minidoc-signature-face))
               (if minidoc-show-location
                   (propertize (concat "   " (minidoc--location e))
                               'face 'minidoc-dim-face)
                 ""))
              lines)
        (dolist (d (minidoc-entry-doc e))
          (push (propertize (concat (make-string (length prefix) ?\s) "  " d)
                            'face (if dim 'minidoc-dim-face 'minidoc-doc-face))
                lines))))
    (when (> total (length shown))
      (push (propertize (format "... and %d more" (- total (length shown)))
                        'face 'minidoc-dim-face)
            lines))
    (nreverse lines)))

(defun minidoc--hide ()
  "Remove the overlay."
  (when minidoc--overlay
    (delete-overlay minidoc--overlay)
    (setq minidoc--overlay nil))
  (setq minidoc--shown nil))

(defun minidoc--show-overlay (lines)
  "Show LINES above the current line without modifying the buffer."
  (let* ((indent (make-string (current-indentation) ?\s))
         (text (mapconcat (lambda (l) (concat indent l)) lines "\n"))
         (bol (line-beginning-position)))
    (when minidoc--overlay (delete-overlay minidoc--overlay))
    (if (> bol (point-min))
        ;; Hang the text after the end of the previous line, so that the
        ;; cursor is never drawn in front of it.
        (progn
          (setq minidoc--overlay (make-overlay (1- bol) (1- bol)))
          (overlay-put minidoc--overlay 'after-string (concat "\n" text)))
      (setq minidoc--overlay (make-overlay bol bol))
      (overlay-put minidoc--overlay 'before-string (concat text "\n")))
    (overlay-put minidoc--overlay 'minidoc t)))

(defun minidoc--update (&optional buffer)
  "Show the documentation relevant at point in BUFFER."
  (when (and (or (null buffer) (eq buffer (current-buffer)))
             (bound-and-true-p minidoc-mode)
             (not (minibufferp)))
    (condition-case err
        (let* ((ctx (minidoc--context))
               (entries (and ctx (minidoc--select (car ctx) (cdr ctx))))
               (key (and entries (list ctx (line-beginning-position)))))
          (cond
           ((null entries) (minidoc--hide))
           (t
            (let ((lines (minidoc--format entries (cdr ctx))))
              (when (memq minidoc-display-style '(overlay both))
                (unless (and minidoc--overlay (equal key minidoc--shown))
                  (minidoc--show-overlay lines)))
              (when (and (memq minidoc-display-style '(echo both))
                         (not (active-minibuffer-window)))
                (let ((message-log-max nil))
                  (message "%s" (string-join lines "\n"))))
              (setq minidoc--shown key)))))
      (error (minidoc--hide)
             (message "minidoc: %s" (error-message-string err))))))

(defun minidoc--post-command ()
  "Hide a stale overlay and schedule an update."
  (when (and minidoc--overlay
             (not (eql (cadr minidoc--shown) (line-beginning-position))))
    (minidoc--hide))
  (when (timerp minidoc--timer) (cancel-timer minidoc--timer))
  (setq minidoc--timer
        (run-with-idle-timer minidoc-idle-delay nil
                             #'minidoc--update (current-buffer))))

;;;; Export

(defun minidoc--md-cell (s)
  "Escape S for use in a Markdown table cell."
  (replace-regexp-in-string "|" "\\\\|" s))

(defun minidoc--arg-doc (entry)
  "Return (ARGUMENTS . REST) of the doc of ENTRY.
ARGUMENTS is the first comment line when it is parenthesised, as
in \"// (int operator, int first, int second)\", else nil."
  (let ((doc (minidoc-entry-doc entry)))
    (if (and (eq (minidoc-entry-kind entry) 'function)
             doc (string-match-p "\\`(.*)\\'" (car doc)))
        (cons (car doc) (cdr doc))
      (cons nil doc))))

(defun minidoc--export-string (project)
  "Return the Markdown documentation of PROJECT."
  (let* ((root (minidoc-project-root project))
         (all (minidoc--all-entries project))
         (by-file (seq-group-by #'minidoc-entry-file all))
         (by-file (sort by-file (lambda (a b) (string< (car a) (car b)))))
         (count (lambda (kind list)
                  (cl-count kind list :key #'minidoc-entry-kind))))
    (with-temp-buffer
      (insert (format "# Mini documentation: %s\n\n"
                      (file-name-nondirectory (directory-file-name root))))
      (insert (format "_Generated by minidoc.el on %s: %d functions, %d variables in %d files._\n\n"
                      (format-time-string "%Y-%m-%d")
                      (funcall count 'function all)
                      (funcall count 'variable all)
                      (length by-file)))
      (dolist (group by-file)
        (let* ((entries (sort (copy-sequence (cdr group))
                              (lambda (a b) (< (minidoc-entry-line a)
                                               (minidoc-entry-line b)))))
               (funs (cl-remove 'variable entries :key #'minidoc-entry-kind))
               (vars (cl-remove 'function entries :key #'minidoc-entry-kind)))
          (insert (format "## `%s`\n\n" (file-relative-name (car group) root)))
          (when funs
            (insert "### Functions\n\n")
            (dolist (e funs)
              (let ((ad (minidoc--arg-doc e)))
                (insert (format "#### `%s%s`\n\n```cpp\n%s\n```\n\n"
                                (minidoc-entry-qual e) (minidoc-entry-name e)
                                (minidoc-entry-sig e)))
                (when (car ad)
                  (insert (format "- **Arguments:** `%s`\n" (car ad))))
                (insert (format "- **Line:** %d\n\n" (minidoc-entry-line e)))
                (when (cdr ad)
                  (insert (string-join (cdr ad) "\n") "\n\n")))))
          (when vars
            (insert "### Variables\n\n"
                    "| Name | Type | Description | Line |\n"
                    "|------|------|-------------|------|\n")
            (dolist (e vars)
              (insert (format "| `%s%s` | `%s` | %s | %d |\n"
                              (minidoc-entry-qual e) (minidoc-entry-name e)
                              (minidoc--md-cell (minidoc-entry-type e))
                              (minidoc--md-cell
                               (string-join (minidoc-entry-doc e) " "))
                              (minidoc-entry-line e))))
            (insert "\n"))))
      (buffer-string))))

;;;; Commands

;;;###autoload
(defun minidoc-export (file)
  "Write all the mini documentation of the current project to FILE (Markdown)."
  (interactive
   (list (read-file-name "Export mini docs to: " (car (minidoc--root)) nil nil
                         minidoc-export-file)))
  (let* ((root (minidoc--root))
         (project (minidoc--scan-project (car root) (cdr root))))
    (with-temp-file file
      (insert (minidoc--export-string project)))
    (message "minidoc: wrote %d entries to %s"
             (length (minidoc--all-entries project)) file)))

;;;###autoload
(defun minidoc-batch-export ()
  "Export from the command line.
Usage: emacs --batch -l minidoc.el -f minidoc-batch-export ROOT [OUTPUT]"
  (let* ((root (file-name-as-directory
                (expand-file-name (or (pop command-line-args-left) "."))))
         (out (expand-file-name (or (pop command-line-args-left)
                                    minidoc-export-file)
                                root))
         (project (minidoc--scan-project root t)))
    (with-temp-file out
      (insert (minidoc--export-string project)))
    (message "minidoc: wrote %d entries to %s"
             (length (minidoc--all-entries project)) out)))

(defun minidoc-rescan ()
  "Scan the whole project again."
  (interactive)
  (setq minidoc--root-cache nil)
  (let* ((root (minidoc--root))
         (project (minidoc--scan-project (car root) (cdr root))))
    (message "minidoc: %d documented names under %s"
             (hash-table-count (minidoc-project-table project)) (car root))))

(defun minidoc-show ()
  "Show the mini documentation relevant at point in the echo area."
  (interactive)
  (let* ((ctx (minidoc--context))
         (entries (and ctx (minidoc--select (car ctx) (cdr ctx)))))
    (if entries
        (message "%s" (string-join (minidoc--format entries (cdr ctx)) "\n"))
      (message "minidoc: nothing documented here"))))

(defun minidoc-goto ()
  "Jump to a documented declaration.
Uses the name at point when it is documented, else asks for one."
  (interactive)
  (let* ((ctx (minidoc--context))
         (name (or (car ctx)
                   (completing-read
                    "Documented name: "
                    (hash-table-keys (minidoc-project-table (minidoc--project)))
                    nil t)))
         (entries (if ctx
                      (minidoc--select name (cdr ctx))
                    (minidoc--lookup name)))
         (entry (cond
                 ((null entries) (user-error "No documentation for %s" name))
                 ((null (cdr entries)) (car entries))
                 (t (let* ((alist (mapcar (lambda (e)
                                            (cons (format "%s   %s"
                                                          (minidoc-entry-sig e)
                                                          (minidoc--location e))
                                                  e))
                                          entries))
                           (choice (completing-read "Which one: " alist nil t)))
                      (cdr (assoc choice alist)))))))
    (when (fboundp 'xref-push-marker-stack) (xref-push-marker-stack))
    (find-file (minidoc-entry-file entry))
    (goto-char (point-min))
    (forward-line (1- (minidoc-entry-line entry)))))

(defvar minidoc-mode-map (make-sparse-keymap)
  "Keymap of `minidoc-mode'.  Empty by default, bind what you like.")

;;;###autoload
(define-minor-mode minidoc-mode
  "Show comment-based mini documentation for C and C++ names."
  :lighter " mdoc"
  :keymap minidoc-mode-map
  (if minidoc-mode
      (progn
        (add-hook 'post-command-hook #'minidoc--post-command nil t)
        (add-hook 'after-save-hook #'minidoc--after-save nil t))
    (remove-hook 'post-command-hook #'minidoc--post-command t)
    (remove-hook 'after-save-hook #'minidoc--after-save t)
    (minidoc--hide)))

(defun minidoc--turn-on ()
  "Enable `minidoc-mode' in C and C++ buffers."
  (when (derived-mode-p 'c-mode 'c++-mode 'c-ts-mode 'c++-ts-mode)
    (minidoc-mode 1)))

;;;###autoload
(define-globalized-minor-mode global-minidoc-mode minidoc-mode
  minidoc--turn-on)

(provide 'minidoc)
;;; minidoc.el ends here
