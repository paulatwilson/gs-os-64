# Little Code Person: training preparation

Two 1,000-step models have been trained. The first, before the latest books and lines, ran on the Mac GPU in 33 seconds and gave muddled replies. The second used the updated corpus and ran on the Mac GPU in 47.3 seconds. Its reported validation loss was 5.517, averaged over ten randomly sampled batches. A few sampled completions were shorter and more character-like than the first model's, but still included muddled phrases. This small sample does not establish an overall improvement. The small Llama-style model is initialised from random numbers. It uses a 4,000-piece tokenizer and contains 2,539,200 parameters. A float32 llama2.c model and tokenizer are about 10.2 MB together; the checkpoint and training software are much larger and stay in `work/brain/`.

The model and export code under `tools/brain/llama2c/` is from [llama2.c](https://github.com/karpathy/llama2.c), commit `350e04fe35433e6d2941dce5a1f53308f87058eb`, MIT licence; see the included licence. No pre-trained model is downloaded or used.

## 20,000-step NPC experiment

The 11 December run used 810 labelled examples and took 1,034.8 seconds on the Mac GPU. Its logged mixed validation loss was 4.167. In a separate comparison using the same ten sampled batches per source at each checkpoint, base validation loss fell from 4.80 at 5,000 steps to 4.38 at 20,000, and dialogue loss fell from 3.28 to 3.03. Situation validation loss rose from 1.66 to 1.88, a possible sign of overfitting; these are small sampled checks, not full evaluation. A few completions were coherent but included exact copies of training lines; others were muddled. No conclusion about a larger model follows from this test.

The original situation token files were saved in that run's `situation-data/` folder before rebuilding. The updated situation file has 3,022 examples, split into 2,720 training and 302 validation examples.

A second 20,000-step NPC run on the expanded set took 871.9 seconds on the Mac GPU. In the same ten-batch-per-source checkpoint check, situation validation loss fell from 1.60 at 5,000 steps to 1.45 at 15,000 and was 1.46 at 20,000. The held-out situations changed between runs, so those scores cannot be directly compared. Five sampled replies from the final checkpoint were still muddled and often missed the requested mood. More training or data has not yet produced usable conversation.

A medium model trained for 20,000 steps on the same expanded data took 1,977.3 seconds on the Mac GPU. Its exported model is 48,664,092 bytes, plus the tokenizer. Using `evaluate.py` with the same fixed samples, medium versus small losses were: base 4.214 versus 4.373, modern books 3.856 versus 4.022, situations 1.497 versus 1.560, and dialogue 3.043 versus 3.163. Lower is better, but this is a small sample. The medium model produced some coherent replies, including exact copies of training lines, and some replies were irrelevant or muddled. At 10,000 steps its situation loss was 1.488, so further training did not clearly improve that source by 20,000. Later GS/OS runtime checks are described below.

The 200,000-step medium run finished in 20,417.7 seconds on the Mac GPU. With the fixed checkpoint comparison, 20,000 to 200,000 steps reduced base loss from 4.203 to 3.900 and dialogue loss from 3.050 to 2.397, but situation loss increased from 1.539 to 1.706. These are sampled checks, not full-corpus measurements. Eight of 24 final-checkpoint replies exactly copied labelled training responses; some fitted the situation, others did not, and other replies remained muddled. No single checkpoint was best on every source. The final model passed `test-gs.py` through the Tinker library on an isolated QEMU disk, including file-error and cancellation checks; this is a runtime check, not proof of dialogue quality. All output from this run remains non-commercial.

## Focused situation experiment

`python3 tools/brain/audit_situations.py` checks the prepared lines against their source and tokenizer. The current set has 3,022 examples across 24 moods and 397 mood/situation pairs. Its existing split has 2,720 training and 302 held-out examples, with no exact reply in both sets and no held-out reply exactly matching a line in `lines.txt`. All held-out label pairs also appear in training, so this checks new wording for familiar situations, not unfamiliar situations. These checks do not establish whether the labels are appropriate. Add `--review` to list the examples grouped by their labels; they have not all been reviewed for meaning.

`tools/brain/focus.py` is a separate proposed experiment. It begins with a saved model's weights and a **new** optimizer, not a resume of the old optimizer. It trains on complete labelled examples, scoring reply tokens and end-of-reply rather than the prompt or padding. The experiment samples only situation lines, so it may make the model worse at general language. The tokenizer and training and held-out data must match the original run; the script refuses a mismatch and saves the situation token files with the new run. It preserves the source model's non-commercial status.

For a 600-step test from the overnight run's 20,000-step checkpoint:

```sh
python3 tools/brain/focus.py work/brain/runs-noncommercial/20261211-023627-49464/checkpoint-020000.pt --start
```

Omit `--start` for a plan. The script measures all 302 held-out replies before training and every 200 steps. With the source checkpoint the full held-out reply loss was 3.388; the overnight run's 100,000-step and final checkpoints scored 3.461 and 3.555 on the same check. Lower is better, but this does not by itself show whether generated replies fit. Use `--measure` without `--start` to repeat the full held-out check on a checkpoint. Compare generated replies and general-language scores as well, using `evaluate.py` and `compare.py`. The small early checks justified trying the 20,000-step checkpoint; they do not prove it is the best starting point.

Paul ran the focused experiment for 600 steps on the Mac GPU. Held-out reply loss was 3.388 at the start, 3.246 at 200 steps, 3.253 at 400, and 3.293 at 600. On fixed general-language samples the 200-step checkpoint was close to its source, while the final checkpoint was slightly worse. The 200-step checkpoint is the best of these by full held-out reply loss; this does not establish the best quality by itself. Its sample replies still included muddled or inappropriate answers and copied training lines. Its exported model passed the isolated GS/OS Tinker smoke test. It remains a non-commercial experiment.

In 24 fixed samples using eight familiar label pairs, the 200-step checkpoint copied eight labelled training replies exactly; all eight had those same labels. The 400-step checkpoint copied 14, of which 11 had the same labels and three had different labels. This is a small sample: a different label does not prove an answer is wrong, and non-exact answers still need review. It does not establish that the model reliably chooses fitting replies.

`tools/brain/label_test.py CHECKPOINT` measures how much situation labels affect the likelihood of each held-out reply. For each of 302 replies it compares the original label with one other known situation in the same mood, keeping the reply fixed. On the same pairs, the 20,000-step source preferred the original label for 202/302; the 200-step focused checkpoint for 210/302; and the 200,000-step checkpoint for 208/302. These are teacher-forced likelihood comparisons, not generated answers or a measure of meaning. Some replies can fit both situations, so an alternative is not necessarily wrong. `--output` saves the detailed comparisons inside `work/brain/` without replacing an existing report.

The next proposed experiment starts from the same 20,000-step source and uses `--balanced`: choose a mood/situation pair uniformly, then choose one of its examples. The earlier focused run chose examples uniformly, so pairs with more lines appeared more often. This changes the sampling, not the model or the data. Rare pairs will be repeated more, which may increase memorisation. It is a hypothesis to test, not a known improvement.

```sh
python3 tools/brain/focus.py work/brain/runs-noncommercial/20261211-023627-49464/checkpoint-020000.pt --balanced --start
```

The balanced run finished in 109.5 seconds. Its full held-out reply loss was 3.280 at 200 steps, compared with 3.246 for the original focused run. On the same 302 label comparisons it preferred the original label 206 times, compared with 210 for the original focused run. These small differences do not establish a general winner; the test's alternative label can also fit the reply. No case for a longer balanced run has been established.

`tools/brain/reply_study.py FIRST_CHECKPOINT SECOND_CHECKPOINT --output work/brain/REPORT.json` compares generated replies on 40 reproducibly selected held-out label pairs. It requires matching situation splits and tokenizers and will not overwrite a report. The first focused and balanced 200-step checkpoints both completed all 40 replies; respectively 13 and 15 were exact copies of labelled training lines. In each, five of those copies had different labels from the prompt. This does not automatically judge fluency or fit. Manual inspection found both suitable and muddled replies in each run. The report is `work/brain/reply-study-focus-v-balanced.json`.

`situation_analysis.py CHECKPOINT LABEL_TEST_REPORT` groups the 302 label comparisons by the situation name's token length and by the number of training examples for its exact label. For the first focused checkpoint, the original label was preferred for 49/76 comparisons with labels of 1–4 tokens, 127/182 with 5–7, and 34/44 with 8 or more. This does not show that shorter labels help. For labels with 1–4, 5–9 and 10+ training examples, the corresponding counts were 54/83, 85/128 and 71/91. The balanced experiment did not improve these counts. These are observational groups containing different situations, and some alternative labels can also fit; they do not establish what caused the differences.

`rare_situations.py` lists the training and held-out counts per label. In the current set, 108 of 397 pairs have four or fewer training lines. `work/brain/situation-coverage-20261211.md` contains the complete list. More varied examples for underrepresented situations may be worth trying. Do not change labels or start another run solely on the basis of these observations.

The current 302 held-out lines have been frozen in `work/brain/npc/situations/heldout-frozen.json`, without changing the source or token files. If new situation lines are added, `python3 tools/brain/npc_data.py --holdout work/brain/npc/situations/heldout-frozen.json` puts new replies into training and keeps the existing validation token file identical. It refuses to run if a held-out line is missing or changed, a held-out reply gains a different label, or the tokenizer has changed. Without `--holdout`, the old automatic split is used and the held-out set may change. Do not rebuild token files during training.

`expand_situations.py` prepares additions in a separate folder without changing the original source or token files. It requires new replies to use existing labels, rejects duplicates, verifies the old token streams and keeps the held-out token file identical. `focus.py --situations FOLDER` accepts an expanded training set only after checking its hashes, tokenizer, original-data superset and unchanged holdout. It snapshots the actual tokens with the new run. Freezing the old held-out set supports comparison on those 302 replies, not an assessment of new labels or newly added wording.

For the first small test, the assistant drafted 30 lines across six underrepresented situations in `work/brain/lines-situations-extra.txt`. These are assistant drafts, not lines written by Paul. The prepared set is `work/brain/npc/situations-expanded-v3/`. About 10% of its focused-training examples are drawn from the 30 additions; the remaining original examples come from the same seeded draws as the previous unbalanced experiment. Only ten of the 302 held-out examples are in those six situations, so targeted results will be very uncertain. Repeated exposure to the small set can cause memorisation.

```sh
python3 tools/brain/focus.py work/brain/runs-noncommercial/20261211-023627-49464/checkpoint-020000.pt --situations work/brain/npc/situations-expanded-v3 --start
```

Paul ran the expanded-data experiment for 600 steps. Full held-out reply loss was 3.388 at the start, 3.242 at 200 steps, 3.259 at 400 and 3.293 at 600; the previous focused run scored 3.246 at 200. On the same 302 teacher-forced label comparisons, the expanded 200-step checkpoint preferred the original label 206 times versus 210 for the previous focused checkpoint. For the ten held-out comparisons in the six targeted situations, both preferred the original label eight times. These differences are small and the targeted sample is too small to establish an improvement. Some generated replies still did not fit. The exported 200-step model passed the isolated GS/OS Tinker smoke test; this checks the runtime, not the quality of its replies. No further training has been started.

If the draft file changes, prepare a new folder with `python3 tools/brain/expand_situations.py --output work/brain/npc/NEW_FOLDER`; the prepared data cannot be silently reused with edited drafts. Compare the full held-out loss and `label_test.py` on the unchanged holdout, and compare generated replies with `reply_study.py --allow-different-training`. This flag is intentional: the two models have different training sets even though their holdout and tokenizer match. `--labels-from work/brain/lines-situations-extra.txt` narrows the generated-reply study to the six labels in the draft file; these labels are still checked against the holdout.

## Draft conversation experiment

`work/brain/conversations-context-draft.jsonl` contains 64 **assistant-drafted** exchanges: 48 for training and 16 held out, across eight familiar mood/situation pairs. It does not replace either of Paul's lines files. The `conversation_data.py` preparation checks the format, token boundaries, labels and exact train/validation overlaps and keeps the prepared tokens separately in `work/brain/npc/conversations-context-v1/`. The held-out examples use familiar situations and similar questions; they are not an independent test of general conversation. Two held-out joke requests ask about different subjects while retaining the same mood and situation.

The proposed short run begins with the earlier 200-step focused model. It mixes about 25% draft conversations with original situation examples, uses reply-only loss, and measures both the old 302-example situation holdout and the new 16-example conversation holdout every 50 steps:

```sh
python3 tools/brain/focus.py work/brain/runs-noncommercial/20261211-121506-focus-81060/checkpoint-000200.pt --conversation work/brain/npc/conversations-context-v1 --extra-fraction 0.25 --steps 200 --checkpoint-every 50 --start
```

The 200-step experiment took 49.5 seconds. At the start, full held-out reply loss was 3.246 for the original situations and 4.253 for the draft conversations. At step 50 it was 3.286 and 3.963 respectively; by step 200 it was 3.342 and 4.151. Lower is better. Step 50 was the best conversation score measured, while the original situation score worsened slightly. This is a small experiment, not proof of general conversation ability.

In a teacher-forced check swapping user messages within the same mood and situation, the starting model preferred the original message for 8 of 16 replies, and both step 50 and step 200 preferred it for 9 of 16. Some swapped messages have similar meanings and can both fit, so this does not measure understanding. Fixed-seed generated replies were still often irrelevant or muddled, including at step 50. The step 200 samples also included a potentially offensive word. Earlier situation-only samples included exact training lines and some wrong situations. The model is not ready for unrestricted conversation. Repeated exposure to only 48 draft exchanges can cause memorisation. The saved reports are `work/brain/conversation-context-baseline-usercheck.json`, `work/brain/conversation-context-50.json` and `work/brain/conversation-context-200.json`. The next useful work is a wider, carefully reviewed set of distinct user requests and replies, followed by a separate holdout and another comparison.

`tools/brain/conversation_test.py CHECKPOINT --data work/brain/npc/conversations-context-v1` measures held-out reply loss, prints the same-situation message check and generates fixed-seed replies for human review. Add `--output work/brain/NEW_REPORT.json` to save a new report without overwriting another. The conversation column in `compare.py` uses randomly selected validation windows, so it is not the same measurement as the full reply loss. `python3 tools/brain/test_conversation.py` checks the prepared data and reply masks without training. The present GS/OS `Brain` worker accepts mood and situation labels, not the user's words; the conversation prompt and game integration remain untested there. Results inherit the source checkpoint's non-commercial terms.

`python3 tools/brain/test_focus.py` checks the response and padding masks without training. The 302 held-out replies were also checked for exact full-line matches against the current base training text; none were found. Similar phrases or passages in books were not ruled out.

## Check before starting

- `python3 tools/brain/train.py --noncommercial` prints a plan without training.
- `--size medium` selects a larger six-layer model, approximately 48.8 MB including its tokenizer. The default `--size small` keeps the original model. Both start from scratch.
- The proposed 1,000 steps use 512 tokens each, about 512,000 token exposures. It is only an initial experiment, not a promise of useful dialogue. The model learns from books as well as any lines in `work/brain/lines.txt`.
- The non-commercial option draws about 80% of its batches from the base corpus, including Paul's repeated lines, and 20% from the separate modern books. It is a hobby experiment with non-commercial, attribution and share-alike terms. Keep its checkpoints and outputs separate and do not treat them as cleared for commercial use.
- `python3 tools/brain/npc_data.py` prepares the labelled lines from `work/brain/lines-situations.txt` and, when its archive is present, the separate EmpatheticDialogues corpus. It does not alter either of Paul's lines files. It holds out complete character responses and uses the dialogue dataset's original validation split. Re-run it if the tokenizer or situation lines change.
- Add `--npc` to use these examples. With `--noncommercial --npc`, about 15% of batches use Paul's labelled situations, 5% use EmpatheticDialogues, and the rest use the original base and modern-book mix. Without `--noncommercial`, only Paul's situation lines are added. The original `--noncommercial` behaviour is unchanged without `--npc`. These proportions are an experiment, not a guarantee that the model will follow the labels.
- To continue a labelled line at inference, use the same prefix, for example `[Mood: Happy] [Situation: Greeting the user] -> "`. The conversation dataset uses a separate `[User] ... [Reply] ...` format. The labelled format has been tried with trained models; it does not guarantee that the response fits the situation.
- The script checks that the modern token files match the current tokenizer, records hashes and writes a new run directory. If `lines.txt` changes, run `python3 tools/brain/build.py` and `python3 tools/brain/noncommercial.py` before training.
- If Paul approves a run, use `python3 tools/brain/train.py --noncommercial --start`. Omitting `--noncommercial` selects the base books only. Both modes save a checkpoint, a llama2.c float32 model and provenance under `work/brain/` at the end. It also saves a numbered checkpoint every 250 steps; automatic resume is not implemented yet.
- To evaluate a checkpoint, run `python3 tools/brain/evaluate.py work/brain/runs-noncommercial/RUN/checkpoint.pt`, substituting the actual run directory. The script uses fixed prompts and fixed validation batches, and checks each source against the checkpoint's recorded hash. Numbered checkpoints work too. It skips a source when matching validation data is unavailable. Compare scores between models only when the source and tokenizer match. Its samples are not a full assessment of personality or quality.
- The evaluator marks an exact copy of a labelled situation training response when the checkpoint's matching situation training tokens are available. It does not detect close paraphrases, copies from other sources, or lines cut off before the closing quote. An unmarked reply is not proof of originality.
- Exact copies are additionally marked as having the same labels as the prompt, or different labels. A different label does not prove the line is unsuitable: the same words can fit more than one situation. Replies that are not exact copies still need human judgement.
- Add `--samples 3` to test three replies for each prompt, using the same three seeds each time. `--seed` changes the first seed. These samples help a person review consistency; they do not automatically judge whether a reply fits the mood or situation.
- Use `--prompts known` with `evaluate.py` or `compare.py` to test eight mood/situation pairs present in the current situation training set. The default `legacy` set keeps earlier comparisons reproducible: only three of its eight pairs appear verbatim in the current training set, so the other five test generalisation to different labels. `--prompts both` uses both sets. Check whether labels are actually present again if the training set changes.
- Once a run has finished, `python3 tools/brain/compare.py work/brain/runs-noncommercial/RUN` compares its saved checkpoints using the same fixed batches and three samples per prompt. Add `--replies` to see every sample. Exact-copy counts cover only labelled situation training lines; a lower count does not establish better replies. Do not evaluate a checkpoint while it is still being written.
- `python3 tools/brain/export_checkpoint.py RUN/checkpoint-000200.pt RUN/model-000200.bin` exports a numbered checkpoint without overwriting an existing file. Use its own run's tokenizer; the model remains under `work/brain/` and retains the source's non-commercial terms.

## Tools and validation

PyTorch 2.15.0 and NumPy are installed in `work/brain/python/`, alongside SentencePiece. Reinstall with `python3 -m pip install --target work/brain/python sentencepiece 'torch==2.15.0' numpy pypdf`. No model weights are installed by this command. Device availability can differ between environments; check the printed plan before starting.

An untrained model was checked with a synthetic forward and backward pass without an optimiser update. A randomly initialised export was also loaded by the matching llama2.c C runner with the tokenizer. This checks basic formats only, not trained output quality or all prompts. These checks did not train a model.

The corpus cleaner is heuristic and has not been proofread line by line. The model is experimental and may repeat unsuitable or biased language from the books. Keep the non-commercial and base outputs separate.

## Running inside GS/OS 64

The standard QEMU configuration currently uses 512 MB of RAM. A program has a 1 GB virtual address region, of which its heap has nearly 768 MB of address space; that is not a promise of physical RAM. The GS/OS `mmap` compatibility function currently reads a file into an allocated buffer rather than mapping it directly. The model needs memory for weights as well as the tokenizer, inference state and the rest of the game.

`tinker/lib/Brain.tnkl` starts the `brain` command as a separate worker via `Programs`. The game supplies paths to a model and tokenizer **from the same run**, plus the mood and situation. Poll `brainRead` from a timer, collect the output, and use it only after `brainDone` and a zero `brainEndCode`. On failure or timeout, use a written fallback. After cancelling a worker, keep reading until it ends, so its output slot is released. `tools/brain/BrainExample.tnkr` shows the pattern. Do not poll in a tight loop: it can starve the worker.

The worker constructs the labelled prompt, checks basic model and tokenizer file structure, bounds the output and rejects invalid UTF-8, control characters, and generated tag brackets. It cannot check that two structurally valid files are a matching pair; keep them together. It cannot tell whether a reply makes sense. It reloads the model for each reply and returns errors inside its own process. The underlying C wrapper uses the matching MIT-licensed `llama2.c/run.c`, from the same pinned commit as the model code.

On an isolated 512 MB GS/OS QEMU disk on the Mac with HVF, a Tinker program successfully asked the 20,000-step medium model for replies and handled a missing model, truncated model and tokenizer, pending status and ten successive cancellations. A separate worker check took about 1.8 to 2.7 seconds for a few replies and observed up to 59.6 MB resident, sampled every 20 ms. This is not a precise peak or a game-frame test, and it does not establish speed on other hardware. The model's replies still need a written fallback and further quality checks. The example's timer belongs to its own window; an existing game should add polling to its existing timer rather than replace it.

After building GS/OS and its Tinker libraries, repeat the isolated test with a completed model and its matching tokenizer:

```sh
python3 tools/brain/test-gs.py work/brain/runs-noncommercial/RUN/model.bin work/brain/runs-noncommercial/RUN/tokenizer.bin
```

Replace `RUN` with the run directory. The script keeps its test disk and log in a new folder under `work/brain/`; it does not use or remove the normal disk. These models and test disks using the non-commercial corpus must remain non-commercial.

Host smoke test, substituting an existing completed run for `RUN`:

```sh
cc -O2 -std=c99 tools/brain/brain_runtime.c tools/brain/brain_smoke.c -lm -o /tmp/gs-brain-smoke
/tmp/gs-brain-smoke work/brain/runs-noncommercial/RUN/model.bin work/brain/runs-noncommercial/RUN/tokenizer.bin
```

The medium 20,000-step model produced two complete greedy replies in this C prototype on the Mac. Both matched the Python model's greedy output for the same prompts. This checks those two cases only; it is not a general tokenizer, quality, speed or GS/OS test.

The non-commercial NPC dialogue data is [EmpatheticDialogues](https://github.com/facebookresearch/EmpatheticDialogues), by Hannah Rashkin, Eric Michael Smith, Margaret Li and Y-Lan Boureau, [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). The original archive stays in `work/brain/noncommercial/datasets/`. The preparation script checks its published SHA-256 and pairs consecutive utterances within each conversation; it replaces the dataset's `_comma_` markers. The material concerns human experiences and has not been individually reviewed for game suitability. Its use remains non-commercial.
