// Command record-gore records the answers of Gore's solver on generated problems. The text it
// prints is the corpus that tests/gore replays against the solver of dicxx; the README.md beside
// the corpus describes the format.
//
// The program imports an internal package of Gore, so it builds only inside Gore's module:
// record.sh exports the pinned revision, copies this file into the export and runs it there.
//
// The declarations complete, shape, randomProblem, randomExclusions and layered and the list of
// shapes are copied from internal/solver/verify_test.go of Gore (github.com/7mind/gore, MIT
// licence) at revision 742f5dd. The program compares them with that file before it records
// anything.
package main

import (
	"crypto/sha256"
	_ "embed"
	"encoding/hex"
	"errors"
	"flag"
	"fmt"
	"go/ast"
	"go/parser"
	"go/token"
	"math/rand"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"

	"github.com/7mind/gore/internal/solver"
)

// source is this file. Its digest names the recorder in the header of the corpus.
//
//go:embed main.go
var source []byte

const (
	// goreRevision is the revision of Gore whose solver is recorded and whose generators are copied.
	goreRevision = "742f5ddd085f180423e81632705de8c88a2724f4"
	// generatorsFile holds the originals of the copied generators, relative to the root of Gore.
	generatorsFile = "internal/solver/verify_test.go"

	// problemSeed is the seed of TestVerifyAgreesWithExhaustivePlanning, so that the random problems
	// are the first of those that Gore itself compares with exhaustive planning.
	problemSeed = 20261206
	// activationSeed seeds the choice of the activations under which a random problem is solved.
	activationSeed = 20261207
	// scaleSeed is the seed of TestVerifyScale.
	scaleSeed = 1

	// randomProblems is a multiple of the number of shapes: every shape gets the same share.
	randomProblems = 2400
	// maxComplete bounds the complete activations under which a problem is solved.
	maxComplete = 16
	// maxPartial bounds the activations, neither empty nor complete, under which a problem is solved.
	maxPartial = 8
	// wholeBudget lets Verify use DefaultBudget.
	wholeBudget = 0
	// smallBudget is the budget of the second verification of a random problem.
	smallBudget = 7
)

// scales are the problems of TestVerifyScale with the pairs that Gore examines for them.
var scales = []struct{ keys, axes, choices, pairs int }{
	{2000, 8, 3, 16827},
	{5000, 16, 2, 30772},
	{20000, 20, 3, 1104113},
}

// ---- the generators, copied from Gore ----

// complete enumerates the complete activations of a problem.
func complete(p *solver.Problem) []solver.Activation {
	acts := []solver.Activation{make(solver.Activation, len(p.Axes))}
	for axis, n := range p.Axes {
		var next []solver.Activation
		for _, a := range acts {
			for ch := int32(0); ch < n; ch++ {
				b := append(solver.Activation(nil), a...)
				b[axis] = ch
				next = append(next, b)
			}
		}
		acts = next
	}
	return acts
}

type shape struct {
	cycles    bool // dependencies in any direction, also on the key itself
	sets      bool
	mutators  bool
	outside   bool // provided keys and fallbacks
	maxKeys   int
	maxAxes   int
	exclusion int // 0 none, 1 independent conjunctions, 2 conjunctions that forbid a region only together
}

func randomProblem(r *rand.Rand, s shape) *solver.Problem {
	p := &solver.Problem{}
	for i := 0; i < 1+r.Intn(s.maxAxes); i++ {
		p.Axes = append(p.Axes, int32(2+r.Intn(2)))
	}
	p.Keys = 2 + r.Intn(s.maxKeys-1)
	p.IsSet = make([]bool, p.Keys)
	p.Provided = make([]bool, p.Keys)
	p.Fallback = make([]int32, p.Keys)
	tags := func(prob float64) []solver.Point {
		var ts []solver.Point
		for axis, n := range p.Axes {
			if r.Float64() < prob {
				ts = append(ts, solver.Point{Axis: int32(axis), Choice: int32(r.Intn(int(n)))})
			}
		}
		return ts
	}
	deps := func(k int) []int32 {
		var ds []int32
		for d := 0; d < p.Keys; d++ {
			switch {
			case d > k && r.Float64() < 0.35:
				ds = append(ds, int32(d))
			case s.cycles && d < k && r.Float64() < 0.12:
				ds = append(ds, int32(d))
			case s.cycles && d == k && r.Float64() < 0.03:
				ds = append(ds, int32(d))
			}
		}
		return ds
	}
	for k := 0; k < p.Keys; k++ {
		p.Fallback[k] = solver.None
		key := int32(k)
		switch {
		case s.sets && r.Float64() < 0.25:
			p.IsSet[k] = true
			for e := r.Intn(4); e > 0; e-- {
				p.Bindings = append(p.Bindings, solver.Binding{Key: key, Kind: solver.Element, Tags: tags(0.35), Deps: deps(k)})
			}
		default:
			for d := r.Intn(4); d > 0; d-- {
				p.Bindings = append(p.Bindings, solver.Binding{Key: key, Kind: solver.Define, Tags: tags(0.45), Deps: deps(k)})
			}
			if s.mutators && r.Float64() < 0.3 {
				for m := 1 + r.Intn(2); m > 0; m-- {
					// a mutator does not list the key it mutates
					var ds []int32
					for _, d := range deps(k) {
						if d != key {
							ds = append(ds, d)
						}
					}
					p.Bindings = append(p.Bindings, solver.Binding{Key: key, Kind: solver.Mutate, Tags: tags(0.3), Deps: ds})
				}
			}
			if s.outside {
				switch x := r.Float64(); {
				case x < 0.15:
					p.Provided[k] = true
				case x < 0.3 && p.Keys > 1:
					f := r.Intn(p.Keys - 1)
					if f >= k {
						f++
					}
					if s.cycles || f > k {
						p.Fallback[k] = int32(f)
					}
				}
			}
		}
	}
	p.Roots = []int32{0}
	if r.Float64() < 0.3 {
		p.Roots = append(p.Roots, 1)
	}
	return p
}

func randomExclusions(r *rand.Rand, p *solver.Problem, mode int) [][]solver.Point {
	point := func(axis int) solver.Point {
		return solver.Point{Axis: int32(axis), Choice: int32(r.Intn(int(p.Axes[axis])))}
	}
	var ex [][]solver.Point
	independent := func() {
		for n := r.Intn(3); n > 0; n-- {
			var conj []solver.Point
			for axis := range p.Axes {
				if r.Float64() < 0.5 {
					conj = append(conj, point(axis))
				}
			}
			if len(conj) > 0 {
				ex = append(ex, conj)
			}
		}
	}
	switch mode {
	case 1:
		independent()
	case 2:
		// one conjunction per choice of a pivot axis, all with the same other points: together
		// they forbid a region that none of them forbids alone
		if len(p.Axes) < 2 {
			independent()
			break
		}
		pivot := r.Intn(len(p.Axes))
		var shared []solver.Point
		for axis := range p.Axes {
			if axis != pivot && r.Float64() < 0.5 {
				shared = append(shared, point(axis))
			}
		}
		for ch := int32(0); ch < p.Axes[pivot]; ch++ {
			if r.Float64() < 0.15 {
				continue // a hole now and then
			}
			ex = append(ex, append([]solver.Point{{Axis: int32(pivot), Choice: ch}}, shared...))
		}
		independent()
	}
	return ex
}

// shapes returns the shapes of TestVerifyAgreesWithExhaustivePlanning.
func shapes() []shape {
	return []shape{
		{maxKeys: 6, maxAxes: 3},
		{sets: true, mutators: true, maxKeys: 6, maxAxes: 3},
		{sets: true, mutators: true, maxKeys: 6, maxAxes: 3, exclusion: 1},
		{sets: true, mutators: true, maxKeys: 6, maxAxes: 3, exclusion: 2},
		{cycles: true, maxKeys: 5, maxAxes: 3},
		{cycles: true, sets: true, mutators: true, maxKeys: 6, maxAxes: 3, exclusion: 1},
		{cycles: true, sets: true, mutators: true, outside: true, maxKeys: 7, maxAxes: 4, exclusion: 2},
		{sets: true, mutators: true, outside: true, maxKeys: 8, maxAxes: 4, exclusion: 1},
	}
}

// layered builds a problem in which every key has a binding under every activation, so that
// nothing lets verification stop early. A third of the keys fork on one axis.
func layered(r *rand.Rand, keys, axes, choices int) *solver.Problem {
	p := &solver.Problem{Keys: keys, IsSet: make([]bool, keys), Provided: make([]bool, keys), Fallback: make([]int32, keys), Roots: []int32{0}}
	for a := 0; a < axes; a++ {
		p.Axes = append(p.Axes, int32(choices))
	}
	for k := 0; k < keys; k++ {
		p.Fallback[k] = solver.None
		deps := func() []int32 {
			var ds []int32
			for j := 0; j < 2 && k+1 < keys; j++ {
				ds = append(ds, int32(k+1+r.Intn(min(keys-k-1, 40))))
			}
			return ds
		}
		if r.Float64() < 0.3 {
			axis := int32(r.Intn(axes))
			for ch := 0; ch < choices; ch++ {
				p.Bindings = append(p.Bindings, solver.Binding{Key: int32(k), Tags: []solver.Point{{Axis: axis, Choice: int32(ch)}}, Deps: deps()})
			}
		} else {
			p.Bindings = append(p.Bindings, solver.Binding{Key: int32(k), Deps: deps()})
		}
	}
	return p
}

// ---- the comparison of the copies with their originals ----

// shapeList is the name under which declarations returns the literal of type []shape of a file.
const shapeList = "the list of shapes"

// copied names the declarations that must have the same text here and in generatorsFile.
var copied = []string{"complete", "shape", "randomProblem", "randomExclusions", shapeList, "layered"}

// declarations returns the text of the functions, of the types and of the literal of type []shape
// of a Go file, by name.
func declarations(path string, src []byte) (map[string]string, error) {
	fset := token.NewFileSet()
	file, err := parser.ParseFile(fset, path, src, parser.SkipObjectResolution)
	if err != nil {
		return nil, err
	}
	textOf := func(n ast.Node) string {
		return string(src[fset.Position(n.Pos()).Offset:fset.Position(n.End()).Offset])
	}
	out := map[string]string{}
	for _, decl := range file.Decls {
		switch d := decl.(type) {
		case *ast.FuncDecl:
			if d.Recv == nil {
				out[d.Name.Name] = textOf(d)
			}
		case *ast.GenDecl:
			for _, spec := range d.Specs {
				if t, ok := spec.(*ast.TypeSpec); ok {
					out[t.Name.Name] = textOf(t)
				}
			}
		}
	}
	lists := 0
	ast.Inspect(file, func(n ast.Node) bool {
		if lit, ok := n.(*ast.CompositeLit); ok {
			if array, ok := lit.Type.(*ast.ArrayType); ok && array.Len == nil {
				if elem, ok := array.Elt.(*ast.Ident); ok && elem.Name == "shape" {
					out[shapeList] = textOf(lit)
					lists++
				}
			}
		}
		return true
	})
	if lists != 1 {
		return nil, fmt.Errorf("%s has %d literals of type []shape, expected one", path, lists)
	}
	return out, nil
}

// checkCopies reports a copied declaration whose text differs from its original in Gore.
func checkCopies(gore string) error {
	path := filepath.Join(gore, generatorsFile)
	original, err := os.ReadFile(path)
	if err != nil {
		return err
	}
	theirs, err := declarations(path, original)
	if err != nil {
		return err
	}
	ours, err := declarations("main.go", source)
	if err != nil {
		return err
	}
	for _, name := range copied {
		if theirs[name] == "" || theirs[name] != ours[name] {
			return fmt.Errorf("%s differs from its original in %s at revision %s", name, generatorsFile, goreRevision)
		}
	}
	return nil
}

// ---- questions and answers ----

// solved is an activation with the solution that Gore plans under it.
type solved struct {
	activation solver.Activation
	solution   *solver.Solution
}

// verified is a budget with the verdict that Gore reaches within it.
type verified struct {
	budget  int
	verdict *solver.Verdict
	// made holds every finding in the order in which OnFinding received it.
	made []solver.Finding
}

// record is a problem with the questions that are asked about it and, once answered, the answers.
type record struct {
	name    string
	problem *solver.Problem
	// excluded is the Excluded of every verification of the problem.
	excluded [][]solver.Point
	solved   []solved
	verified []verified
}

// unset returns the activation of a problem that chooses nothing.
func unset(p *solver.Problem) solver.Activation {
	act := make(solver.Activation, len(p.Axes))
	for axis := range act {
		act[axis] = solver.Unset
	}
	return act
}

// partial enumerates the activations of a problem that are neither empty nor complete.
func partial(p *solver.Problem) []solver.Activation {
	acts := []solver.Activation{{}}
	for _, n := range p.Axes {
		var next []solver.Activation
		for _, a := range acts {
			next = append(next, append(append(solver.Activation(nil), a...), solver.Unset))
			for ch := int32(0); ch < n; ch++ {
				next = append(next, append(append(solver.Activation(nil), a...), ch))
			}
		}
		acts = next
	}
	var out []solver.Activation
	for _, a := range acts {
		chosen := 0
		for _, ch := range a {
			if ch != solver.Unset {
				chosen++
			}
		}
		if chosen > 0 && chosen < len(a) {
			out = append(out, a)
		}
	}
	return out
}

// sample returns the activations if there are at most n of them, and otherwise n of them that r
// chooses, in the order they had.
func sample(r *rand.Rand, acts []solver.Activation, n int) []solver.Activation {
	if len(acts) <= n {
		return acts
	}
	chosen := r.Perm(len(acts))[:n]
	sort.Ints(chosen)
	out := make([]solver.Activation, 0, n)
	for _, at := range chosen {
		out = append(out, acts[at])
	}
	return out
}

// randomQuestions generates the random problems with the activations and the budgets to ask about.
func randomQuestions() []*record {
	// the problems come from a generator of their own, as in Gore's test: asking does not change them
	problemRand := rand.New(rand.NewSource(problemSeed))
	activationRand := rand.New(rand.NewSource(activationSeed))
	all := shapes()
	var out []*record
	for i := 0; i < randomProblems; i++ {
		s := all[i%len(all)]
		p := randomProblem(problemRand, s)
		q := &record{name: fmt.Sprintf("random-%d", i), problem: p}
		q.excluded = randomExclusions(problemRand, p, s.exclusion)
		acts := []solver.Activation{unset(p)}
		acts = append(acts, sample(activationRand, complete(p), maxComplete)...)
		acts = append(acts, sample(activationRand, partial(p), maxPartial)...)
		for _, act := range acts {
			q.solved = append(q.solved, solved{activation: act})
		}
		q.verified = []verified{{budget: wholeBudget}, {budget: smallBudget}}
		out = append(out, q)
	}
	return out
}

// answer asks Gore the questions of a record and returns the record with Gore's answers.
func answer(q *record) (*record, error) {
	c, err := solver.Compile(q.problem)
	if err != nil {
		return nil, fmt.Errorf("%s: %w", q.name, err)
	}
	out := &record{name: q.name, problem: q.problem, excluded: q.excluded}
	for _, s := range q.solved {
		solution, err := c.Solve(s.activation)
		if err != nil {
			return nil, fmt.Errorf("%s: %w", q.name, err)
		}
		out.solved = append(out.solved, solved{activation: s.activation, solution: solution})
	}
	for _, v := range q.verified {
		var made []solver.Finding
		collect := func(f solver.Finding) { made = append(made, f) }
		verdict, err := c.Verify(solver.VerifyOptions{Excluded: q.excluded, Budget: v.budget, OnFinding: collect})
		if err != nil {
			return nil, fmt.Errorf("%s: %w", q.name, err)
		}
		out.verified = append(out.verified, verified{budget: v.budget, verdict: verdict, made: made})
	}
	return out, nil
}

// answerAll answers every record.
func answerAll(questions []*record) ([]*record, error) {
	var out []*record
	for _, q := range questions {
		a, err := answer(q)
		if err != nil {
			return nil, err
		}
		out = append(out, a)
	}
	return out, nil
}

// scaleRecords verifies the problems of TestVerifyScale. That Gore examines the pairs which that
// test expects shows that layered is the generator of Gore.
func scaleRecords() ([]*record, error) {
	var out []*record
	for _, s := range scales {
		q := &record{
			name:     fmt.Sprintf("layered-%d-%d-%d", s.keys, s.axes, s.choices),
			problem:  layered(rand.New(rand.NewSource(scaleSeed)), s.keys, s.axes, s.choices),
			verified: []verified{{budget: wholeBudget}},
		}
		a, err := answer(q)
		if err != nil {
			return nil, err
		}
		if v := a.verified[0].verdict; !v.OK() || v.Examined != s.pairs {
			return nil, fmt.Errorf("%s: Gore examines %d pairs and reports %d findings, TestVerifyScale expects %d and none",
				q.name, v.Examined, len(v.Findings), s.pairs)
		}
		out = append(out, a)
	}
	return out, nil
}

// ---- the text of the corpus ----

const (
	// corpusName and formatVersion open the corpus; the version changes with the grammar.
	corpusName    = "gore-solver"
	formatVersion = 1
	// absent stands for None and for Unset, and for a list without elements where a list is one token.
	absent = "-"
	// listSeparator joins the elements of a list that is one token.
	listSeparator = ","
	// pointSeparator joins the axis and the choice of a point.
	pointSeparator = ":"
	// hexDigits are the digits of a revision and of a digest.
	hexDigits = "0123456789abcdef"
	// nameCharacters are the characters of the name of a problem.
	nameCharacters = "abcdefghijklmnopqrstuvwxyz0123456789-"
)

// digestLength is the number of hexadecimal digits of a SHA-256 digest.
var digestLength = hex.EncodedLen(sha256.Size)

var kindNames = map[solver.Kind]string{solver.Define: "define", solver.Mutate: "mutate", solver.Element: "element"}

var statusNames = map[solver.Status]string{
	solver.Unreached: "u", solver.Bound: "b", solver.Imported: "i", solver.Delegated: "d", solver.Failed: "f",
}

var issueNames = map[solver.IssueKind]string{
	solver.Missing:                  "missing",
	solver.Conflict:                 "conflict",
	solver.UndeterminedElement:      "undetermined-element",
	solver.UndeterminedMutator:      "undetermined-mutator",
	solver.MutatorWithoutDefinition: "mutator-without-definition",
	solver.Cycle:                    "cycle",
}

var flagNames = map[bool]string{false: "0", true: "1"}

// nameOf returns the token of a value. A value without a token cannot be recorded.
func nameOf[V comparable](names map[V]string, value V) string {
	name, ok := names[value]
	if !ok {
		panic(fmt.Sprintf("the corpus has no token for %v", value))
	}
	return name
}

// namesOf returns the tokens of a sequence of values.
func namesOf[V comparable](names map[V]string, values []V) []string {
	out := make([]string, 0, len(values))
	for _, v := range values {
		out = append(out, nameOf(names, v))
	}
	return out
}

type integer interface{ ~int | ~int32 | ~int64 }

// num returns the token of a number. The corpus holds no negative numbers.
func num[N integer](n N) string {
	if n < 0 {
		panic(fmt.Sprintf("the corpus cannot hold the negative number %d", n))
	}
	return strconv.FormatInt(int64(n), 10)
}

// opt returns the token of an index, of None or of Unset.
func opt(n int32) string {
	if n == solver.None {
		return absent
	}
	return num(n)
}

func nums(ns []int32) []string {
	out := make([]string, 0, len(ns))
	for _, n := range ns {
		out = append(out, num(n))
	}
	return out
}

func opts(ns []int32) []string {
	out := make([]string, 0, len(ns))
	for _, n := range ns {
		out = append(out, opt(n))
	}
	return out
}

// lists returns one token per list.
func lists(ls [][]int32) []string {
	out := make([]string, 0, len(ls))
	for _, l := range ls {
		if len(l) == 0 {
			out = append(out, absent)
		} else {
			out = append(out, strings.Join(nums(l), listSeparator))
		}
	}
	return out
}

func points(ps []solver.Point) []string {
	out := make([]string, 0, len(ps))
	for _, p := range ps {
		out = append(out, num(p.Axis)+pointSeparator+num(p.Choice))
	}
	return out
}

func issue(is solver.Issue) []any {
	kind := nameOf(issueNames, is.Kind)
	return []any{kind, "key", num(is.Key), "bindings", nums(is.Bindings), "axis", opt(is.Axis), "cycle", nums(is.Cycle)}
}

func finding(f solver.Finding) []any {
	return append(issue(f.Issue), "cube", opts(f.Cube), "example", opts(f.Example), "regions", num(f.Regions))
}

// text builds a corpus line by line.
type text struct{ strings.Builder }

// line writes one line. A part is a token or a sequence of tokens.
func (t *text) line(parts ...any) {
	var tokens []string
	for _, part := range parts {
		switch part := part.(type) {
		case string:
			tokens = append(tokens, part)
		case []string:
			tokens = append(tokens, part...)
		default:
			panic(fmt.Sprintf("a line cannot hold %T", part))
		}
	}
	t.WriteString(strings.Join(tokens, " "))
	t.WriteByte('\n')
}

func (t *text) record(q *record) {
	p := q.problem
	t.line("problem", q.name)
	t.line("axes", nums(p.Axes))
	t.line("keys", num(p.Keys))
	t.line("sets", namesOf(flagNames, p.IsSet))
	t.line("provided", namesOf(flagNames, p.Provided))
	t.line("fallback", opts(p.Fallback))
	t.line("roots", nums(p.Roots))
	for _, b := range p.Bindings {
		t.line("binding", num(b.Key), nameOf(kindNames, b.Kind), "tags", points(b.Tags), "deps", nums(b.Deps))
	}
	for _, conjunction := range q.excluded {
		t.line("exclusion", points(conjunction))
	}
	for _, s := range q.solved {
		sol := s.solution
		t.line("solve", opts(s.activation))
		t.line("status", namesOf(statusNames, sol.Status))
		t.line("def", opts(sol.Def))
		t.line("mutators", lists(sol.Mutators))
		t.line("members", lists(sol.Members))
		t.line("order", nums(sol.Order))
		t.line("parent", opts(sol.Parent))
		t.line("undetermined", nums(sol.Undetermined))
		for _, is := range sol.Issues {
			t.line(append([]any{"issue"}, issue(is)...)...)
		}
	}
	for _, v := range q.verified {
		t.line("verify", "budget", num(v.budget))
		for _, f := range v.verdict.Findings {
			t.line(append([]any{"finding"}, finding(f)...)...)
		}
		for _, f := range v.made {
			t.line(append([]any{"on-finding"}, finding(f)...)...)
		}
		t.line("reached", namesOf(flagNames, v.verdict.Reached))
		t.line("used", namesOf(flagNames, v.verdict.Used))
		t.line("unused", nums(v.verdict.Unused))
		t.line("incomplete", nameOf(flagNames, v.verdict.Incomplete))
		t.line("examined", num(v.verdict.Examined))
	}
	t.line("end")
}

// render prints answered records as a corpus.
func render(records []*record) string {
	solutions, verdicts := 0, 0
	for _, q := range records {
		solutions += len(q.solved)
		verdicts += len(q.verified)
	}
	digest := sha256.Sum256(source)
	var t text
	t.line("corpus", corpusName, num(formatVersion))
	t.line("gore", goreRevision)
	t.line("recorder", hex.EncodeToString(digest[:]))
	t.line("seeds", "problems", num(problemSeed), "activations", num(activationSeed), "scale", num(scaleSeed))
	t.line("counts", "problems", num(len(records)), "solutions", num(solutions), "verdicts", num(verdicts))
	for _, q := range records {
		t.record(q)
	}
	return t.String()
}

// ---- the parser ----

// syntaxError is a line that the grammar does not allow.
type syntaxError struct {
	line int
	what string
}

func (e syntaxError) Error() string { return fmt.Sprintf("line %d: %s", e.line, e.what) }

// reader reads a corpus line by line. Every line is consumed by the rule that expects it: there
// is no line that the reader skips.
type reader struct {
	lines []string
	next  int
}

// fields are the tokens of one line; next is the first that was not consumed.
type fields struct {
	line   int
	tokens []string
	next   int
}

func (f *fields) fail(format string, args ...any) {
	panic(syntaxError{f.line, fmt.Sprintf(format, args...)})
}

// done reports that every line was consumed.
func (r *reader) done() bool { return r.next == len(r.lines) }

// keyword returns the first token of the next line, or nothing at the end of the text.
func (r *reader) keyword() string {
	if r.done() {
		return ""
	}
	word, _, _ := strings.Cut(r.lines[r.next], " ")
	return word
}

// take consumes the next line, which must begin with the keyword.
func (r *reader) take(keyword string) *fields {
	f := &fields{line: r.next + 1}
	if r.done() {
		f.fail("the text ends where a line %q is expected", keyword)
	}
	f.tokens = strings.Split(r.lines[r.next], " ")
	r.next++
	for _, tok := range f.tokens {
		if tok == "" {
			f.fail("tokens are separated by single spaces and no line is empty")
		}
	}
	f.word(keyword)
	return f
}

func (f *fields) more() bool { return f.next < len(f.tokens) }

func (f *fields) token() string {
	if !f.more() {
		f.fail("the line ends too early")
	}
	f.next++
	return f.tokens[f.next-1]
}

// word consumes a token that must be the given one.
func (f *fields) word(word string) {
	if tok := f.token(); tok != word {
		f.fail("%q where %q is expected", tok, word)
	}
}

// end checks that the line has no more tokens.
func (f *fields) end() {
	if f.more() {
		f.fail("unexpected %q at the end of the line", f.tokens[f.next])
	}
}

// number parses a decimal number without a sign and without leading zeros.
func number[N integer](f *fields, tok string) N {
	n, err := strconv.ParseInt(tok, 10, 64)
	if err != nil || n < 0 || strconv.FormatInt(n, 10) != tok || int64(N(n)) != n {
		f.fail("%q is not a number", tok)
	}
	return N(n)
}

func (f *fields) num() int32 { return number[int32](f, f.token()) }

func (f *fields) opt() int32 {
	tok := f.token()
	if tok == absent {
		return solver.None
	}
	return number[int32](f, tok)
}

// nums consumes numbers up to the given word, which stays, or up to the end of the line.
func (f *fields) nums(until string) []int32 {
	var out []int32
	for f.more() && f.tokens[f.next] != until {
		out = append(out, f.num())
	}
	return out
}

// expect checks that the line has at least n more tokens.
func (f *fields) expect(n int) {
	if len(f.tokens)-f.next < n {
		f.fail("the line ends too early")
	}
}

// opts consumes one index or absence per element.
func (f *fields) opts(n int) []int32 {
	f.expect(n)
	out := make([]int32, 0, n)
	for i := 0; i < n; i++ {
		out = append(out, f.opt())
	}
	return out
}

// list consumes a list that is one token.
func (f *fields) list() []int32 {
	tok := f.token()
	if tok == absent {
		return nil
	}
	var out []int32
	for _, element := range strings.Split(tok, listSeparator) {
		out = append(out, number[int32](f, element))
	}
	return out
}

// points consumes points up to the given word, which stays, or up to the end of the line.
func (f *fields) points(until string) []solver.Point {
	var out []solver.Point
	for f.more() && f.tokens[f.next] != until {
		tok := f.token()
		axis, choice, ok := strings.Cut(tok, pointSeparator)
		if !ok {
			f.fail("%q is not a point", tok)
		}
		out = append(out, solver.Point{Axis: number[int32](f, axis), Choice: number[int32](f, choice)})
	}
	return out
}

// valueOf is the inverse of nameOf.
func valueOf[V comparable](f *fields, names map[V]string, tok string) V {
	for value, name := range names {
		if name == tok {
			return value
		}
	}
	f.fail("unknown token %q", tok)
	panic("unreachable")
}

// valuesOf consumes one named value per element.
func valuesOf[V comparable](f *fields, names map[V]string, n int) []V {
	f.expect(n)
	out := make([]V, 0, n)
	for i := 0; i < n; i++ {
		out = append(out, valueOf(f, names, f.token()))
	}
	return out
}

func (f *fields) issue() solver.Issue {
	is := solver.Issue{Kind: valueOf(f, issueNames, f.token())}
	f.word("key")
	is.Key = f.num()
	f.word("bindings")
	is.Bindings = f.nums("axis")
	f.word("axis")
	is.Axis = f.opt()
	f.word("cycle")
	is.Cycle = f.nums("cube")
	return is
}

func (f *fields) finding(axes int) solver.Finding {
	out := solver.Finding{Issue: f.issue()}
	f.word("cube")
	out.Cube = f.opts(axes)
	f.word("example")
	out.Example = f.opts(axes)
	f.word("regions")
	out.Regions = int(f.num())
	f.end()
	return out
}

// hex consumes a token of n hexadecimal digits in lower case.
func (f *fields) hex(n int) string {
	tok := f.token()
	if len(tok) != n || strings.Trim(tok, hexDigits) != "" {
		f.fail("%q is not a hexadecimal number of %d digits", tok, n)
	}
	return tok
}

func (r *reader) record() *record {
	f := r.take("problem")
	q := &record{name: f.token(), problem: &solver.Problem{}}
	if strings.Trim(q.name, nameCharacters) != "" {
		f.fail("%q is not a name", q.name)
	}
	f.end()
	p := q.problem

	f = r.take("axes")
	p.Axes = f.nums("")
	f = r.take("keys")
	p.Keys = int(f.num())
	f.end()
	f = r.take("sets")
	p.IsSet = valuesOf(f, flagNames, p.Keys)
	f.end()
	f = r.take("provided")
	p.Provided = valuesOf(f, flagNames, p.Keys)
	f.end()
	f = r.take("fallback")
	p.Fallback = f.opts(p.Keys)
	f.end()
	f = r.take("roots")
	p.Roots = f.nums("")
	for r.keyword() == "binding" {
		f = r.take("binding")
		b := solver.Binding{Key: f.num(), Kind: valueOf(f, kindNames, f.token())}
		f.word("tags")
		b.Tags = f.points("deps")
		f.word("deps")
		b.Deps = f.nums("")
		p.Bindings = append(p.Bindings, b)
	}
	for r.keyword() == "exclusion" {
		f = r.take("exclusion")
		conjunction := f.points("")
		if len(conjunction) == 0 {
			f.fail("an exclusion has at least one point")
		}
		q.excluded = append(q.excluded, conjunction)
	}

	for r.keyword() == "solve" {
		f = r.take("solve")
		s := solved{activation: f.opts(len(p.Axes)), solution: &solver.Solution{}}
		f.end()
		sol := s.solution
		f = r.take("status")
		sol.Status = valuesOf(f, statusNames, p.Keys)
		f.end()
		f = r.take("def")
		sol.Def = f.opts(p.Keys)
		f.end()
		f = r.take("mutators")
		for k := 0; k < p.Keys; k++ {
			sol.Mutators = append(sol.Mutators, f.list())
		}
		f.end()
		f = r.take("members")
		for k := 0; k < p.Keys; k++ {
			sol.Members = append(sol.Members, f.list())
		}
		f.end()
		f = r.take("order")
		sol.Order = f.nums("")
		f = r.take("parent")
		sol.Parent = f.opts(p.Keys)
		f.end()
		f = r.take("undetermined")
		sol.Undetermined = f.nums("")
		for r.keyword() == "issue" {
			f = r.take("issue")
			sol.Issues = append(sol.Issues, f.issue())
			f.end()
		}
		q.solved = append(q.solved, s)
	}
	for r.keyword() == "verify" {
		f = r.take("verify")
		f.word("budget")
		v := verified{budget: int(f.num()), verdict: &solver.Verdict{}}
		f.end()
		for r.keyword() == "finding" {
			v.verdict.Findings = append(v.verdict.Findings, r.take("finding").finding(len(p.Axes)))
		}
		for r.keyword() == "on-finding" {
			v.made = append(v.made, r.take("on-finding").finding(len(p.Axes)))
		}
		f = r.take("reached")
		v.verdict.Reached = valuesOf(f, flagNames, p.Keys)
		f.end()
		f = r.take("used")
		v.verdict.Used = valuesOf(f, flagNames, len(p.Bindings))
		f.end()
		f = r.take("unused")
		v.verdict.Unused = f.nums("")
		f = r.take("incomplete")
		v.verdict.Incomplete = valueOf(f, flagNames, f.token())
		f.end()
		f = r.take("examined")
		v.verdict.Examined = int(f.num())
		f.end()
		q.verified = append(q.verified, v)
	}
	r.take("end").end()
	return q
}

// parse reads a corpus. It accepts nothing but the grammar: a line that no rule expects is an error.
func parse(corpus string) (records []*record, err error) {
	defer func() {
		if failure := recover(); failure != nil {
			syntax, ok := failure.(syntaxError)
			if !ok {
				panic(failure)
			}
			records, err = nil, syntax
		}
	}()
	body, terminated := strings.CutSuffix(corpus, "\n")
	if !terminated {
		return nil, errors.New("the last line is not terminated")
	}
	r := &reader{lines: strings.Split(body, "\n")}

	f := r.take("corpus")
	f.word(corpusName)
	f.word(num(formatVersion))
	f.end()
	f = r.take("gore")
	f.hex(len(goreRevision))
	f.end()
	f = r.take("recorder")
	f.hex(digestLength)
	f.end()
	f = r.take("seeds")
	for _, name := range []string{"problems", "activations", "scale"} {
		f.word(name)
		number[int64](f, f.token())
	}
	f.end()
	f = r.take("counts")
	var counts [3]int
	for i, name := range []string{"problems", "solutions", "verdicts"} {
		f.word(name)
		counts[i] = number[int](f, f.token())
	}
	f.end()

	solutions, verdicts := 0, 0
	for !r.done() {
		q := r.record()
		records = append(records, q)
		solutions += len(q.solved)
		verdicts += len(q.verified)
	}
	if counts != [3]int{len(records), solutions, verdicts} {
		f.fail("the corpus has %d problems, %d solutions and %d verdicts", len(records), solutions, verdicts)
	}
	return records, nil
}

// ---- the program ----

func run(revision, gore string) error {
	if revision != goreRevision {
		return fmt.Errorf("the generators are copied from revision %s of Gore, not from %q", goreRevision, revision)
	}
	if err := checkCopies(gore); err != nil {
		return err
	}
	records, err := answerAll(randomQuestions())
	if err != nil {
		return err
	}
	scale, err := scaleRecords()
	if err != nil {
		return err
	}
	records = append(records, scale...)
	corpus := render(records)

	// The parser is the reader of record. Nothing is stored that it cannot read back, or that Gore
	// answers differently when it is asked from the text alone.
	read, err := parse(corpus)
	if err != nil {
		return fmt.Errorf("the recorded corpus does not parse: %w", err)
	}
	if render(read) != corpus {
		return errors.New("the recorded corpus is not what its parser reads")
	}
	again, err := answerAll(read)
	if err != nil {
		return err
	}
	if render(again) != corpus {
		return errors.New("Gore answers the questions of the recorded corpus differently")
	}

	if _, err := os.Stdout.WriteString(corpus); err != nil {
		return err
	}
	solutions, verdicts := 0, 0
	for _, q := range records {
		solutions += len(q.solved)
		verdicts += len(q.verified)
	}
	fmt.Fprintf(os.Stderr, "recorded %d problems, %d solutions and %d verdicts: %d bytes of text\n",
		len(records), solutions, verdicts, len(corpus))
	return nil
}

func main() {
	revision := flag.String("revision", "", "the revision of Gore that the program is built in")
	gore := flag.String("gore", "", "the root of Gore at that revision")
	flag.Parse()
	if *revision == "" || *gore == "" || flag.NArg() != 0 {
		fmt.Fprintln(os.Stderr, "usage: record-gore -revision <commit> -gore <directory> > corpus.txt")
		os.Exit(2)
	}
	if err := run(*revision, *gore); err != nil {
		fmt.Fprintln(os.Stderr, "record-gore:", err)
		os.Exit(1)
	}
}
