# Change Log

## [0.9.0]
- Updated syntax rules to reflect the removal of the `@include_once` directive from Bash++ in favor of the new `@include_always` directive
  - The `@include_once` directive has been removed from Bash++ as of v0.9.0, and `@include` directives now default to including files only once. If you want to include a file every time the directive is reached, you can use the new `@include_always` directive instead.
- Removed the `bashpp.languageServer.showWarnings` setting from the VSCode extension, as it is no longer needed
  - The `-s`/`--suppress-warnings` option has been removed from bpp-lsp as of v0.9.0, and the language server will now always show warnings by default. Users can still configure which warnings to show or suppress using the new `bashpp.languageServer.flags` setting, by passing `-W<warning>` or `-Wno-<warning>` flags to the language server.
- Fixed race condition in activation/deactivation of the language server that could cause multiple instances to run simultaneously
  - Implement a lifecycle serialization queue for the language client to ensure that only one instance of the language server is running at a time, and that it is properly shut down before starting a new instance.

## [0.8.1]
- Added support for bpp-lsp's `-j`/`--threads` option to specify the number of worker threads in the language server
  - This option allows users to configure the performance of the language server by specifying how many worker threads it should use for processing requests.
  - Users can set this option in the VSCode extension settings under `Bash++: Language Server: Thread Count`.
  - By default, the language server will use a number of threads equal to the number of CPU cores available.
- Gated `-b` and `-j` options behind a check for the language server's version to ensure compatibility
  - `-b` was introduced in bpp-lsp v0.8.0, and `-j` was introduced in bpp-lsp v0.8.11
  - If the language server does not support these options, the extension will fall back to default behavior without them, and will show a startup warning to the user

## [0.8.0]

- Added support for bpp-lsp's `-b`/`--target-bash` option to specify the target Bash version for compilation
  - This option allows users to specify which version of Bash they are targeting when writing Bash++ code.
  - The target Bash version affects diagnostics and compatibility checks performed by the language server.
  - Users can set this option in the VSCode extension settings under `Bash++: Language Server: Target Bash Version`.
  - The default target Bash version is 5.2.

## [0.7.0]

- Brought syntax rules up to speed with Bash++ v0.7.0 by adding support for the `@typeof` keyword
  - The `@typeof` directive can be used to determine the type of an object at runtime.
  - It can be used in various contexts, such as in `if` statements or variable assignments.
  - The syntax is: `@typeof {INPUT}`, where `{INPUT}` can be any rvalue, but should be a pointer to an object.
  - The output will be the class name of the object if the input is a valid pointer, or an empty string otherwise.

## [0.5.5]

- Syntax highlighting: properly identify class and object names in object instantations and pointer declarations

## [0.5.4]

- Highlight classes written after `@new`

## [0.5.3]

- Added support for the new Bash++ language server
  - If installed on your system, the language server will be automatically started when you open a Bash++ file in VSCode.
  - The language server provides features such as:
    - Syntax checking
    - Code completion
    - Go to definition
    - Find references
  - The language server can be disabled or configured via the VSCode settings.

## [0.5.2]

- Bug fix: properly highlight `@this` and `@super` as *keywords* within double-quoted strings
 - Also properly highlight `@{this}` and `@{super}` as keywords

## [0.5.1]

- Specially-highlight the `@this` and `@super` keywords even when followed by a "dot chain"
  - I.e., `@this.innerObject.method` should show `@this` highlighted *as a keyword*, and `.innerObject.method` highlighted *as an object reference*
  - Previously, the entire string was simply highlighted as an object reference

## [0.5.0]

- Brought syntax rules up to speed with Bash++ v0.5.0 by adding support for the `@super` keyword

## [0.4.0]

- Brought syntax rules up to speed with Bash++ v0.4.0 by adding support for the `@include` directive's new syntax
  - The `@include` (or `@include_once`) directives can now optionally specify whether the file should be linked dynamically or statically.
  - If linked dynamically, you can also optionally specify where the compiled library will be found at runtime.
  - The syntax is now: `@include [dynamic|static] {PATH} [as "{PATH}"]`
  - This syntax is backwards-compatible with the old syntax, so `@include {PATH}` will still work as before.

## [0.3.1]

- Compatible with VSCode versions at least as old as 1.75.0

## [0.3.0]

- Brought syntax rules up to speed with Bash++ v0.3.0 by adding recognition of the `@dynamic_cast` keyword

## [0.2.1]

- Identify source files as Bash++ even without the `.bpp` extension by checking the shebang line for `bpp` as the interpreter.

## [0.2.0]

- Brought syntax rules up to speed with Bash++ v0.2.0 by adding support for angle-bracket includes such as @include &lt;file&gt;

## [0.0.9]

- Updated syntax rules to reflect the removal of type-casting from Bash++
  - Type-casting may be implemented in a future version of Bash++, but for now, it is not a feature of the language.

## [0.0.8]

- Properly highlight variables within heredocs

## [0.0.7]

- Patched a bug causing valid identifiers to not be recognized
  - Identifiers in Bash++ cannot contain two consecutive underscores. The regex for this in the syntax rules was mistakenly written such that, if the *line* itself contained two consecutive underscores, a valid identifier on that line would not be matched.

## [0.0.6]

- Update syntax rules: methods cannot take non-primitive arguments, but they can take pointers to non-primitive types.

## [0.0.5]

- Updated icon

## [0.0.4]

- Patched a bug introduced in the previous change that messed up highlighting of Bash++ variables within strings.

## [0.0.3]

- Moved Bash++-specific highlighting rules to a higher priority than shell keywords and builtins.
  - This way, Bash++ keywords will be highlighted correctly even if they are also valid shell keywords.
- Changed Language Mode name to `Bash++` instead of `Bash++ Script`.

## [0.0.2]

- Changed publisher name to `rail5`
- Added icon to the extension
- Published the extension to the Visual Studio Code Marketplace

## [0.0.1]

- Initial release
