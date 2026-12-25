# model

Checks a design before and beside the code. You write the states of the thing and what can happen in each; `model` goes through every state that can be reached and shows the shortest run to anything that is wrong.

```sh
clack add model
```

```rust
use model::{explore, Model, Search};

/// Two who each want in. at: 0 outside, 1 wants in, 2 is in.
struct Lock;

impl Model for Lock {
    type State = [u8; 2];
    type Action = usize;
    fn init(&self) -> Vec<[u8; 2]> { vec![[0, 0]] }
    fn actions(&self, s: &[u8; 2], out: &mut Vec<usize>) { out.push(0); out.push(1); }
    fn step(&self, s: &[u8; 2], who: &usize) -> Option<[u8; 2]> {
        let mut n = *s;
        n[*who] = (s[*who] + 1) % 3;
        Some(n)
    }
    fn check(&self, s: &[u8; 2]) -> Result<(), String> {
        if *s == [2, 2] { Err("both are in".to_string()) } else { Ok(()) }
    }
}

fn main() {
    println!("{}", explore(&Lock, Search::all()).verdict);
}
```

```
both are in
     0  [0, 0]
     1  0  ->  [1, 0]
     2  0  ->  [2, 0]
     3  1  ->  [2, 1]
     4  1  ->  [2, 2]
```

[examples/model](../../examples/model) is a whole one: a design, the code for it, and the code with every interleaving of its threads.

## What a result means

- `Proved`: every state was seen, and nothing is wrong in any. Only this is a proof, and it is one of the model, not of the code.
- `Bounded`: it stopped at a limit. Nothing was wrong up to there.
- `Sampled`: runs by chance went well. That is evidence, no proof.
- `Broken`: a run that shows what is wrong.
- `Unknown`: it could not be decided. The text says why.

In a test, `verdict.must_hold()` fails with the run unless it is proved. `verdict.must_break("text")` is for a model that you broke on purpose: a check that never fails says nothing. `all_break(&[("name", verdict), ..])` names those that were not caught.

## Functions

- `explore(&model, search) -> Space`: every state, the nearest first. `search` is `Search::all()`, `Search::states(n)`, `Search::depth(n)` or `Search::folded()`; its fields can be set one by one. A state in which nothing can happen is a deadlock unless `is_end` says otherwise.
- `lives(&model, &space, "name", &goal) -> Verdict`: what has to happen some day. `Goal::Eventually(p)`, `AlwaysAgain(p)`, `Settles(p)` (from some time on always) and `LeadsTo(p, q)`. `Model::fair` says what a scheduler owes each action: `Fair::Weak(group)`, `Fair::Strong(group)` or nothing. The counterexample is a run that ends or comes back to where it was.
- `follows(&model, &mut real, seed, runs, steps) -> Verdict`: goes through the model by chance and does the same with your code, which implements `Real`: `reset`, `apply`, `agrees`. A difference is made as short as it gets.
- `follows_all(&model, &space, &mut real) -> Verdict`: does each step of the model once with your code, after the shortest run to it.
- `linearizable(&object, &history, most) -> History`: whether calls that ran at the same time can be explained by some order of them, one after the other. `Object` says what each call answers. A call without an answer may have happened or not. `Object::key` splits a history into parts that have nothing to do with each other.
- `Recorder`: writes such a history down while threads run. In a `#[test(simulated)]`, `clack test -- --schedules all` does so for every interleaving.

## Symmetry

Where it does not matter which of several is which, `Model::canonical` can give one state for all that are the same but for names, for example with the list sorted. `Search::folded()` then keeps only that one. A `canonical` that merges too much would hide failures, so it is checked on the first million states without it (`symmetry_states`): each has to go on as its canonical state does. If there are more, the result is `Bounded`, not `Proved`.

## Does not do

- It does not read your code. `follows` and `linearizable` are the bridge from the model to it.
- All states are kept in memory: 60 to 80 bytes each for a state of 16 bytes. The most is 4,294,967,294.
- `lives` needs a search without symmetry. There can be 64 groups of actions that are owed something.
- `step` has to give the same result every time.
