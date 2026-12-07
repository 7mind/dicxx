#!/usr/bin/env python3
"""Checks that the tests notice a fixed list of deliberate defects (mutation testing).

Every entry of mutants.py replaces one fragment of one file. The change is applied to a copy of the
tree in a scratch directory, never to the working tree. The tests that the entry names are built
there with the preset of the entry and run with a time limit, in the order of the entry, until one
of them notices the change: it fails, it does not end in time, or its program does not build
because a static assertion of a test fails. A build that fails for any other reason proves
nothing: the entry is invalid.

An entry that the list expects to survive (a gap of the tests, or a change without effect) is
tried against every test of the preset, so that a gap that was closed is found whichever test
closed it.

    python3 tools/mutants/run.py                     every entry
    python3 tools/mutants/run.py --only '<name>'     one entry, by its exact name
    python3 tools/mutants/run.py --group planner     the entries of one group
    python3 tools/mutants/run.py --list              the names

The exit status is 0 when every entry had the outcome that the list expects, 1 when one had not,
and 2 when nothing can be said: a fragment that does not occur exactly once, or tests that fail
without any change. cmake, ninja, ctest and the compiler are taken from PATH.

After internal/tools/mutate/main.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c) 2026
Septimal Mind) at revision 742f5dd.
"""
import argparse
import concurrent.futures
import json
import math
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time

# the tool leaves nothing in the working tree, not even compiled Python
sys.dont_write_bytecode = True

import mutants  # noqa: E402  (after the line above on purpose)

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PRESETS_FILE = 'CMakePresets.json'
# LIBRARY is the directory of the code under test. An error that the compiler reports there,
# outside a constant evaluation that a test asked for, means that the change does not compile.
LIBRARY = 'include'
MAX_JOBS = 32
# A test may take TIME_FACTOR times what it took in the unchanged tree, and at least TIME_LIMIT
# seconds (the default of an option), before it counts as one that does not end.
TIME_FACTOR = 10
TIME_LIMIT = 60
# UNCHANGED_TIME_LIMIT is what a test may take in the unchanged tree, where its time is measured.
UNCHANGED_TIME_LIMIT = 1800
# KILL_GRACE is how long ctest gets to stop a test and to report before it is stopped itself.
KILL_GRACE = 30
# TERMINATION_GRACE is how long a command that is asked to end gets before it is killed.
TERMINATION_GRACE = 5
# BUILD_TIME_LIMIT bounds one build step: a constant evaluation that does not end is not waited for.
BUILD_TIME_LIMIT = 3600
# SHOWN_LINES and SHOWN_COLUMNS are how much of the output of a build or of a test a report quotes.
SHOWN_LINES = 12
SHOWN_COLUMNS = 200

EXIT_EXPECTED = 0
EXIT_UNEXPECTED = 1
EXIT_UNUSABLE = 2

NOTICED = 'noticed'
SURVIVED = 'survived'
INVALID = 'invalid'


class Unusable(Exception):
    """Unusable says why the tool cannot give a verdict at all."""


class Outcome:
    """Outcome is what happened to one entry: `kind` is NOTICED, SURVIVED or INVALID."""

    def __init__(self, kind, test, detail, output):
        self.kind = kind
        self.test = test
        self.detail = detail
        self.output = output
        self.seconds = 0.0


class Processes:
    """Processes runs commands in process groups of their own, so that all of them can be stopped."""

    def __init__(self):
        self._lock = threading.Lock()
        self._running = set()
        self._stopping = False

    def run(self, command, directory, limit):
        """run returns the exit status and the output; the status is None when the limit passed."""
        with self._lock:
            if self._stopping:
                raise Unusable('stopped')
            process = subprocess.Popen(command, cwd=directory, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                                       stderr=subprocess.STDOUT, encoding='utf-8', errors='replace',
                                       start_new_session=True)
            self._running.add(process)
        try:
            try:
                output, _ = process.communicate(timeout=limit)
                return process.returncode, output
            except subprocess.TimeoutExpired:
                self._stop([process])
                output, _ = process.communicate()
                return None, output
        except BaseException:
            # the tool itself is being stopped: nothing it started is left behind
            self._stop([process])
            raise
        finally:
            with self._lock:
                self._running.discard(process)

    def stop_all(self):
        with self._lock:
            self._stopping = True
            running = list(self._running)
        self._stop(running)

    @staticmethod
    def _stop(processes):
        """_stop ends commands and what they started. They are asked first: ninja gives every
        compiler a process group of its own, which no signal to the group of ninja reaches, and
        ends them itself when it is asked to end."""

        def send(process, signal_number):
            try:
                os.killpg(process.pid, signal_number)
            except ProcessLookupError:
                pass

        for process in processes:
            send(process, signal.SIGTERM)
        deadline = time.monotonic() + TERMINATION_GRACE
        for process in processes:
            try:
                process.wait(timeout=max(0.0, deadline - time.monotonic()))
            except subprocess.TimeoutExpired:
                send(process, signal.SIGKILL)
                process.wait()


PROCESSES = Processes()


def is_source(relative):
    """is_source tells what of the tree is copied: not what Git ignores here, and nothing hidden."""
    parts = relative.split(os.sep)
    if parts[-1].startswith('.'):
        return False
    if len(parts) == 1 and (parts[0] in ('build', 'debug', 'result') or parts[0].startswith(('build-', 'result-'))):
        return False
    return parts != ['docs', 'drafts']


def copy_sources(source, destination):
    """copy_sources copies the tree at `source`, the working tree or a copy of it, without build trees."""

    def ignored(directory, names):
        inside = os.path.relpath(directory, source)
        return [name for name in names if not is_source(os.path.normpath(os.path.join(inside, name)))]

    shutil.copytree(source, destination, ignore=ignored, symlinks=True)


def binary_directory(tree, preset):
    """binary_directory returns where the preset builds, which must be inside the tree."""
    with open(os.path.join(tree, PRESETS_FILE), encoding='utf-8') as file:
        presets = json.load(file)
    inside = '${sourceDir}/'
    for configure in presets.get('configurePresets', []):
        if configure.get('name') == preset:
            directory = configure.get('binaryDir', '')
            if not directory.startswith(inside):
                raise Unusable(f'the preset {preset} does not build inside the source directory: every copy '
                               f'of the tree needs a build tree of its own')
            return os.path.join(tree, directory[len(inside):])
    raise Unusable(f'{PRESETS_FILE} has no configure preset {preset}')


class Tree:
    """Tree is a copy of the sources, configured with one preset."""

    def __init__(self, path, preset):
        self.path = path
        self.preset = preset
        self.binary = binary_directory(path, preset)
        self.built = set()

    def configure(self):
        status, output = PROCESSES.run(['cmake', '--preset', self.preset], self.path, BUILD_TIME_LIMIT)
        if status != 0:
            raise Unusable(f'cmake --preset {self.preset} fails in a copy of the tree:\n{output}')

    def targets(self):
        """targets returns, in the order of ctest, every test with what its command needs built.
        ctest tells the command of a test only when its program exists: the tree must be built."""
        status, output = PROCESSES.run(['ctest', '--preset', self.preset, '--show-only=json-v1'], self.path,
                                       BUILD_TIME_LIMIT)
        if status != 0:
            raise Unusable(f'ctest cannot list the tests of the preset {self.preset}:\n{output}')
        listed = {}
        for test in json.loads(output[output.find('{'):output.rfind('}') + 1])['tests']:
            if 'command' not in test:
                raise Unusable(f'ctest does not tell the command of the test {test["name"]}')
            needed = []
            for argument in test['command']:
                # a file of the build tree: the command itself, or the value of -D<name>=<path>
                path = argument.split('=', 1)[-1]
                if os.path.isabs(path) and os.path.commonpath([path, self.binary]) == self.binary:
                    needed.append(os.path.relpath(path, self.binary))
            listed[test['name']] = needed
        return listed

    def build(self, targets, width, keep_going):
        """build builds the targets, or everything for None. It returns None, or the output of a
        build that failed or did not end."""
        # the diagnostics are read below: they are wanted as the compiler words them without a locale
        command = ['env', 'LC_ALL=C', 'cmake', '--build', '--preset', self.preset, '-j', str(width)]
        if targets is not None:
            wanted = [target for target in targets if target not in self.built]
            if not wanted:
                return None
            command += ['--target'] + wanted
        if keep_going:
            command += ['--', '-k', '0']
        status, output = PROCESSES.run(command, self.path, BUILD_TIME_LIMIT)
        if status is None:
            return output + f'\nerror: the build did not end in {BUILD_TIME_LIMIT} s'
        if status != 0:
            return output
        if targets is not None:
            self.built.update(targets)
        return None

    def run(self, pattern, width, limit, patience):
        """run runs the tests whose names match, each for at most `limit` seconds. It returns the
        numbers of the tests that passed and that failed and the output, or None when the run as a
        whole did not end after `patience` seconds."""
        command = ['ctest', '--preset', self.preset, '-R', pattern, '-j', str(width), '--timeout', str(limit)]
        status, output = PROCESSES.run(command, self.path, patience)
        if status is None:
            return None
        # "100% tests passed out of 5", or "80% tests passed, 1 tests failed out of 5"
        verdict = re.search(r'\d+% tests passed(?:, (\d+) tests failed)? out of (\d+)', output)
        if verdict is None or '***Not Run' in output:
            raise Unusable(f'ctest -R {pattern} gives no verdict in {self.path}:\n{output}')
        failed, total = int(verdict.group(1) or 0), int(verdict.group(2))
        return total - failed, failed, output


class Suite:
    """Suite is the tests of a preset: what each needs built and how long each may take."""

    def __init__(self, targets, limits):
        self.targets = targets
        self.limits = limits

    def names(self):
        return list(self.targets)


def exactly(names):
    """exactly returns the regular expression of ctest that matches these test names and no other."""
    return '^(' + '|'.join(re.escape(name) for name in names) + ')$'


DIAGNOSTIC = re.compile(r'^(?P<file>[^:\s][^:]*):\d+:\d+: (?P<kind>fatal error|error|warning|note): (?P<message>.*)$')
OTHER_ERROR = re.compile(r'(^|: )(fatal error|error): ')
EXPANSION = re.compile(r'^(?P<file>[^:\s][^:]*):\d+:\d+:\s+in \S{1,3}constexpr\S{1,3} expansion of ')
INSTANTIATION = re.compile(r'(: In (instantiation|substitution) of )|(:\s+required (from|by) )')
FAILED_ASSERTION = 'static assertion failed'
UNEVALUATED_ASSERTION = 'non-constant condition for static assertion'
UNCAUGHT = 'uncaught exception of type'


def static_assertion(output, tree):
    """static_assertion tells whether a build failed only because static assertions of tests fail.

    It returns (True, the first of them) or (False, the first error that is something else). An
    assertion of a test fails when the compiler says so at a place outside the library, or says
    there that the condition is no constant. In the second case the error that explains why (an
    exception, a call that is not constexpr, a comparison that is no constant, an access out of
    range) is the next one that the compiler reports: inside a constant evaluation that a test
    started, or, when the condition itself calls the function in question, without a word about
    where it came from. Such an error is no reason to call the change invalid. An error in the
    instantiation of a template and a static assertion of the library itself always are, and so is
    a constant evaluation that fails where no static assertion of a test does.
    """
    root = os.path.realpath(tree)
    library = os.path.join(root, LIBRARY)

    def of_a_test(file):
        path = os.path.realpath(os.path.join(root, file))
        return os.path.commonpath([path, root]) == root and os.path.commonpath([path, library]) != library

    def shown(file, message):
        path = os.path.realpath(os.path.join(root, file))
        return (os.path.relpath(path, root) if os.path.commonpath([path, root]) == root else file) + ': ' + message

    first_assertion = None
    first_explanation = None
    first_other = None
    evaluation_of_a_test = False
    instantiation = False
    # the error before this one was an assertion of a test whose condition is no constant
    unevaluated = False
    for line in output.splitlines():
        expansion = EXPANSION.match(line)
        if expansion is not None:
            evaluation_of_a_test = evaluation_of_a_test or of_a_test(expansion.group('file'))
            continue
        if INSTANTIATION.search(line) is not None:
            instantiation = True
            continue
        diagnostic = DIAGNOSTIC.match(line)
        if diagnostic is None:
            if OTHER_ERROR.search(line) is not None:
                first_other = first_other or line.strip()
            continue
        file, kind, message = diagnostic.group('file', 'kind', 'message')
        if kind in ('error', 'fatal error'):
            asserted = message.startswith((FAILED_ASSERTION, UNEVALUATED_ASSERTION))
            explains = (evaluation_of_a_test or unevaluated) and not instantiation and not asserted
            if asserted and of_a_test(file):
                first_assertion = first_assertion or shown(file, message)
            elif explains or (of_a_test(file) and message.startswith(UNCAUGHT)):
                first_explanation = first_explanation or shown(file, message)
            else:
                first_other = first_other or shown(file, message)
            unevaluated = of_a_test(file) and message.startswith(UNEVALUATED_ASSERTION)
        # what precedes a diagnostic describes that diagnostic only
        evaluation_of_a_test = False
        instantiation = False
    if first_other is not None:
        return False, first_other
    if first_assertion is not None:
        return True, first_assertion
    return False, first_explanation or 'the build fails without an error of the compiler'


def last_lines(text, count):
    return '\n'.join(text.rstrip().splitlines()[-count:])


class Examination:
    """Examination applies one entry to a copy of the tree and finds out whether a test notices it."""

    def __init__(self, entry, preset, unchanged, suite, scratch, width, whole, keep):
        self.entry = entry
        self.preset = preset
        self.unchanged = unchanged
        self.suite = suite
        self.scratch = scratch
        self.width = width
        self.whole = whole
        self.keep = keep

    def run(self):
        started = time.monotonic()
        work = tempfile.mkdtemp(prefix='entry-', dir=self.scratch)
        path = os.path.join(work, 'tree')
        try:
            copy_sources(self.unchanged, path)
            changed = os.path.join(path, self.entry.file)
            with open(changed, encoding='utf-8') as file:
                text = file.read()
            if text.count(self.entry.old) != 1:
                raise Unusable(f'{self.entry.name}: the fragment does not occur exactly once in {self.entry.file}')
            with open(changed, 'w', encoding='utf-8') as file:
                file.write(text.replace(self.entry.old, self.entry.new))
            tree = Tree(path, self.preset)
            tree.configure()
            outcome = self.examine(tree)
        finally:
            if not self.keep:
                shutil.rmtree(work, ignore_errors=True)
        if self.keep:
            outcome.detail += f' (kept: {path})'
        outcome.seconds = time.monotonic() - started
        return outcome

    def examine(self, tree):
        named = list(self.entry.tests)
        if not self.whole:
            return self.in_order(tree, named) or Outcome(SURVIVED, None, 'the tests that the entry names pass', '')
        if self.entry.expect == mutants.NOTICED:
            noticed = self.in_order(tree, named)
            if noticed is not None:
                return noticed
        # Every test at once: the usual end of an entry that is expected to survive.
        if tree.build(None, self.width, True) is None:
            limits = self.suite.limits.values()
            ran = tree.run('.', self.width, max(limits), sum(limits) + KILL_GRACE)
            if ran is not None and ran[1] == 0:
                return Outcome(SURVIVED, None, f'all {ran[0]} tests of the preset {self.preset} pass', '')
        noticed = self.in_order(tree, named + [name for name in self.suite.names() if name not in named])
        if noticed is None:
            raise Unusable(f'{self.entry.name}: tests that failed when all ran together pass one by one')
        return noticed

    def in_order(self, tree, names):
        """in_order returns the outcome that the first test that notices the change gives, or None."""
        for name in names:
            failure = tree.build(self.suite.targets[name], self.width, False)
            if failure is not None:
                asserted, what = static_assertion(failure, tree.path)
                return Outcome(NOTICED if asserted else INVALID, name, 'does not build: ' + what, failure)
            limit = self.suite.limits[name]
            ran = tree.run(exactly([name]), 1, limit, limit + KILL_GRACE)
            if ran is None or '***Timeout' in ran[2]:
                return Outcome(NOTICED, name, f'does not end in {limit} s', '')
            if ran[1] != 0:
                return Outcome(NOTICED, name, 'fails', ran[2])
        return None


def unchanged_suite(path, preset, entries, whole, jobs, time_limit):
    """unchanged_suite builds the unchanged copy and runs the tests that the entries will be tried
    against, all of them if `whole`: a test that fails there says nothing about a change."""
    tree = Tree(path, preset)
    tree.configure()
    failure = tree.build(None, jobs, False)
    if failure is not None:
        raise Unusable(f'the unchanged tree does not build with the preset {preset}:\n{last_lines(failure, 40)}')
    targets = tree.targets()
    for entry in entries:
        for name in entry.tests:
            if name not in targets:
                raise Unusable(f'{entry.name}: the preset {preset} has no test {name}')
    names = [name for name in targets if whole or any(name in entry.tests for entry in entries)]
    ran = tree.run(exactly(names), jobs, UNCHANGED_TIME_LIMIT, UNCHANGED_TIME_LIMIT + KILL_GRACE)
    if ran is None or ran[1] != 0 or ran[0] != len(names):
        raise Unusable(f'the tests of the preset {preset} fail without any change:\n'
                       f'{"they did not end in time" if ran is None else last_lines(ran[2], 40)}')
    limits = {}
    for name, seconds in re.findall(r'Test\s+#\d+: (\S+) .*?Passed\s+([\d.]+) sec', ran[2]):
        limits[name] = max(time_limit, math.ceil(TIME_FACTOR * float(seconds)))
    if sorted(limits) != sorted(names):
        raise Unusable(f'ctest does not say how long every test took:\n{last_lines(ran[2], 40)}')
    return Suite(targets, {name: limits.get(name, time_limit) for name in targets})


def label(entry, outcome):
    """label returns the word for the outcome of an entry and whether it is what the list expects."""
    if outcome.kind == INVALID:
        return 'INVALID', False
    if outcome.kind == NOTICED:
        return (NOTICED, True) if entry.expect == mutants.NOTICED else ('NOTICED', False)
    return ('SURVIVED', False) if entry.expect == mutants.NOTICED else (entry.expect, True)


def describe(entry, outcome, verbose):
    word, expected = label(entry, outcome)
    lines = [f'{word:<10}  {entry.name}',
             f'            {outcome.detail if outcome.test is None else outcome.test + " " + outcome.detail}']
    if not expected:
        lines.append(f'            the list expects: {entry.expect}')
    if entry.expect != mutants.NOTICED:
        lines.append(f'            {entry.reason}')
    if outcome.output and (verbose or not expected):
        quoted = last_lines(outcome.output, SHOWN_LINES).splitlines()
        lines += ['            | ' + line[:SHOWN_COLUMNS] for line in quoted]
    return '\n'.join(lines)


def summary(entries, outcomes):
    """summary returns the table of the outcomes per group."""
    columns = ('entries', NOTICED, mutants.EQUIVALENT, mutants.GAP, 'unexpected')
    groups = []
    counts = {}
    for entry in entries:
        if entry.group not in counts:
            groups.append(entry.group)
            counts[entry.group] = dict.fromkeys(columns, 0)
        word, expected = label(entry, outcomes[entry.name])
        counts[entry.group]['entries'] += 1
        counts[entry.group][word if expected else 'unexpected'] += 1
    counts['total'] = {column: sum(counts[group][column] for group in groups) for column in columns}
    width = max(len(name) for name in groups + ['total'])
    rows = ['  '.join([f'{"group":<{width}}'] + [f'{column:>10}' for column in columns])]
    for group in groups + ['total']:
        rows.append('  '.join([f'{group:<{width}}'] + [f'{counts[group][column]:>10}' for column in columns]))
    return '\n'.join(rows)


def select(arguments):
    entries = list(mutants.MUTANTS)
    names = [entry.name for entry in entries]
    for name in sorted(set(names)):
        if names.count(name) != 1:
            raise Unusable(f'the list has {names.count(name)} entries with the name: {name}')
    for name in arguments.only:
        if name not in names:
            raise Unusable(f'the list has no entry with the name: {name}')
    if arguments.only:
        entries = [entry for entry in entries if entry.name in arguments.only]
    if arguments.group:
        entries = [entry for entry in entries if entry.group in arguments.group]
    if arguments.match:
        entries = [entry for entry in entries if any(text in entry.name for text in arguments.match)]
    if not entries:
        raise Unusable('no entry is selected')
    return entries


def check_fragments(entries):
    """check_fragments refuses a list that does not fit the sources: the code may have moved on."""
    stale = []
    for entry in entries:
        with open(os.path.join(ROOT, entry.file), encoding='utf-8') as file:
            count = file.read().count(entry.old)
        if count != 1:
            stale.append(f'{entry.name}: the fragment occurs {count} times in {entry.file}, expected once:\n'
                         f'{entry.old}')
        elif entry.old == entry.new:
            stale.append(f'{entry.name}: the replacement is the fragment itself')
    if stale:
        raise Unusable(f'{len(stale)} entries do not apply:\n\n' + '\n\n'.join(stale))


def examine_all(entries, arguments, scratch):
    """examine_all returns the outcome of every entry, by name."""
    unchanged = os.path.join(scratch, 'unchanged')
    copy_sources(ROOT, unchanged)
    preset_of = {entry.name: arguments.preset or entry.preset for entry in entries}
    suites = {}
    for preset in sorted(set(preset_of.values())):
        chosen = [entry for entry in entries if preset_of[entry.name] == preset]
        print(f'the unchanged tree, preset {preset}: the tests for {len(chosen)} entries', file=sys.stderr)
        whole = arguments.all_tests or (not arguments.named_tests
                                        and any(entry.expect != mutants.NOTICED for entry in chosen))
        suites[preset] = unchanged_suite(unchanged, preset, chosen, whole, arguments.jobs, arguments.time_limit)

    outcomes = {}
    finished = threading.Lock()

    def examine(entry, width):
        preset = preset_of[entry.name]
        whole = arguments.all_tests or (entry.expect != mutants.NOTICED and not arguments.named_tests)
        outcome = Examination(entry, preset, unchanged, suites[preset], scratch, width, whole, arguments.keep).run()
        with finished:
            outcomes[entry.name] = outcome
            print(f'[{len(outcomes):>3}/{len(entries)}] {label(entry, outcome)[0]:<10} {entry.name}  '
                  f'({outcome.seconds:.0f} s)', file=sys.stderr)

    # First the entries that end with the first test that notices; then those that go through
    # every test. The entries of a batch share the jobs.
    batches = ([entry for entry in entries if entry.expect == mutants.NOTICED],
               [entry for entry in entries if entry.expect != mutants.NOTICED])
    for batch in batches:
        if not batch:
            continue
        workers = min(len(batch), arguments.jobs)
        with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
            futures = [pool.submit(examine, entry, arguments.jobs // workers) for entry in batch]
            try:
                for future in concurrent.futures.as_completed(futures):
                    future.result()
            except BaseException:
                PROCESSES.stop_all()
                for future in futures:
                    future.cancel()
                raise
    return outcomes


def main():
    parser = argparse.ArgumentParser(description='Checks that the tests notice a fixed list of deliberate defects.')
    parser.add_argument('--only', action='append', default=[], metavar='NAME',
                        help='the entry with this exact name (may be given several times)')
    parser.add_argument('--group', action='append', default=[], metavar='GROUP', help='the entries of this group')
    parser.add_argument('--match', action='append', default=[], metavar='TEXT',
                        help='the entries whose name contains this text')
    parser.add_argument('--jobs', type=int, default=min(MAX_JOBS, os.cpu_count() or 1), metavar='N',
                        help='compilers and tests that run at the same time (default: %(default)s)')
    parser.add_argument('--time-limit', type=int, default=TIME_LIMIT, metavar='SECONDS',
                        help=f'what a test may take at least; it may take {TIME_FACTOR} times what it takes in the '
                             f'unchanged tree (default: %(default)s)')
    parser.add_argument('--preset', default=None, metavar='PRESET',
                        help='build with this preset instead of the preset that each entry names')
    parser.add_argument('--all-tests', action='store_true',
                        help='try an entry that survives the tests it names against every test of the preset')
    parser.add_argument('--named-tests', action='store_true',
                        help='try an entry that is expected to survive only against the tests it names')
    parser.add_argument('--scratch', default=None, metavar='DIRECTORY',
                        help='where the scratch directory is made (default: the temporary directory of the system)')
    parser.add_argument('--keep', action='store_true', help='keep the copies of the tree and say where they are')
    parser.add_argument('--verbose', action='store_true', help='quote the output of the test that noticed')
    parser.add_argument('--list', action='store_true', help='list the selected entries and stop')
    arguments = parser.parse_args()
    if arguments.jobs < 1 or arguments.time_limit < 1:
        parser.error('--jobs and --time-limit take positive numbers')
    if arguments.all_tests and arguments.named_tests:
        parser.error('--all-tests and --named-tests exclude each other')

    def stop(signal_number, frame):
        raise KeyboardInterrupt

    # a tool that is started in the background ignores the interrupt of a terminal
    signal.signal(signal.SIGTERM, stop)
    started = time.monotonic()
    scratch = None
    try:
        entries = select(arguments)
        if arguments.list:
            for entry in entries:
                print(f'{entry.group:<12} {entry.preset:<9} {entry.expect:<10} {entry.name}')
            return EXIT_EXPECTED
        check_fragments(entries)
        scratch = tempfile.mkdtemp(prefix='dicxx-mutants-', dir=arguments.scratch)
        outcomes = examine_all(entries, arguments, scratch)
    except Unusable as reason:
        print(f'run.py: {reason}', file=sys.stderr)
        return EXIT_UNUSABLE
    except KeyboardInterrupt:
        PROCESSES.stop_all()
        print('run.py: interrupted', file=sys.stderr)
        return EXIT_UNUSABLE
    finally:
        if scratch is not None and not arguments.keep:
            shutil.rmtree(scratch, ignore_errors=True)

    for entry in entries:
        print(describe(entry, outcomes[entry.name], arguments.verbose))
    unexpected = [entry for entry in entries if not label(entry, outcomes[entry.name])[1]]
    print()
    print(summary(entries, outcomes))
    print()
    print(f'{len(entries)} entries in {time.monotonic() - started:.0f} s with {arguments.jobs} jobs: '
          f'{len(entries) - len(unexpected)} as the list expects, {len(unexpected)} not')
    for entry in unexpected:
        print(f'    {label(entry, outcomes[entry.name])[0]:<10}  {entry.name}')
    return EXIT_UNEXPECTED if unexpected else EXIT_EXPECTED


if __name__ == '__main__':
    sys.exit(main())
