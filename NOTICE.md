# Notices

dicxx is distributed under the MIT licence ([LICENSE](LICENSE)). It is a port: parts of it are
adapted from the two projects below, and their notices are kept here as their licences ask.

## Gore

[Gore](https://github.com/7mind/gore), the Go port of distage, at revision
`742f5ddd085f180423e81632705de8c88a2724f4`. Adapted from it:

- `include/dicxx/solver/`: a transcription of its package `internal/solver`;
- the rest of `include/dicxx/`: written for C++ after the design of its package `distage`; how a
  module becomes a problem of the solver and its answers become plans and reports
  (`planner.hpp`, `plan.hpp`, `verify.hpp`) follows `planner.go`, `plan.go`, `issue.go` and
  `verify.go` closely;
- `tests/solver/` and `tests/core/`: ports of its tests, and
  `tests/solver/corpus/distage-1.2.25.txt.gz`, a copy of its recorded conformance corpus;
- `tests/gore/` and `tools/record-gore/`: a recording of the answers of its solver, made with
  copies of the generators of its tests;
- `include/dicxx/cli/` and `include/dicxx/roles/`: ports of its packages `cli` and `roles` (the
  command-line parser and its help text follow izumi's, as Gore's do);
- `tests/cli/` and `tests/roles/`: ports of the tests of those packages, with a copy of its
  recorded command-line corpus;
- `examples/`: the quickstart and the shop, with the shop's launcher, are its examples, rewritten;
- `docs/activation-semantics.md` and `docs/roles.md`: follow its documents.

Gore is distributed under this licence:

```text
MIT License

Copyright (c) 2026 Septimal Mind

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## izumi

[izumi](https://github.com/7mind/izumi), whose library distage this is a port of. The semantics
are those of `distage-core` 1.2.25 (tag `v1.2.25`). Among the tests are expectations that Gore
transcribed from izumi's `AxisTest`, `PlanVerifierTest` and `SubcontextTest` (branch `develop` at
`27fc6cf79369bbf5250b7c84c34304b51b33a75a`), and the conformance corpus holds the answers of the
released artifact.

izumi is distributed under this licence (its text names no copyright holder):

```text
Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

* Redistributions of source code must retain the above copyright notice, this
  list of conditions and the following disclaimer.

* Redistributions in binary form must reproduce the above copyright notice,
  this list of conditions and the following disclaimer in the documentation
  and/or other materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
