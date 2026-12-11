# Little Code Person: training preparation

Two 1,000-step models have been trained. The first, before the latest books and lines, ran on the Mac GPU in 33 seconds and gave muddled replies. The second used the updated corpus and ran on the Mac GPU in 47.3 seconds. Its reported validation loss was 5.517, averaged over ten randomly sampled batches. A few sampled completions were shorter and more character-like than the first model's, but still included muddled phrases. This small sample does not establish an overall improvement. The small Llama-style model is initialised from random numbers. It uses a 4,000-piece tokenizer and contains 2,539,200 parameters. A float32 llama2.c model and tokenizer are about 10.2 MB together; the checkpoint and training software are much larger and stay in `work/brain/`.

The model and export code under `tools/brain/llama2c/` is from [llama2.c](https://github.com/karpathy/llama2.c), commit `350e04fe35433e6d2941dce5a1f53308f87058eb`, MIT licence; see the included licence. No pre-trained model is downloaded or used.

## 20,000-step NPC experiment

The 11 December run used 810 labelled examples and took 1,034.8 seconds on the Mac GPU. Its logged mixed validation loss was 4.167. In a separate comparison using the same ten sampled batches per source at each checkpoint, base validation loss fell from 4.80 at 5,000 steps to 4.38 at 20,000, and dialogue loss fell from 3.28 to 3.03. Situation validation loss rose from 1.66 to 1.88, a possible sign of overfitting; these are small sampled checks, not full evaluation. A few completions were coherent but included exact copies of training lines; others were muddled. No conclusion about a larger model follows from this test.

The original situation token files were saved in that run's `situation-data/` folder before rebuilding. The updated situation file has 3,022 examples, split into 2,720 training and 302 validation examples.

A second 20,000-step NPC run on the expanded set took 871.9 seconds on the Mac GPU. In the same ten-batch-per-source checkpoint check, situation validation loss fell from 1.60 at 5,000 steps to 1.45 at 15,000 and was 1.46 at 20,000. The held-out situations changed between runs, so those scores cannot be directly compared. Five sampled replies from the final checkpoint were still muddled and often missed the requested mood. More training or data has not yet produced usable conversation.

## Check before starting

- `python3 tools/brain/train.py --noncommercial` prints a plan without training.
- `--size medium` selects a larger six-layer model, approximately 48.8 MB including its tokenizer. The default `--size small` keeps the original model. Both start from scratch; neither size has yet been tested inside GS/OS 64.
- The proposed 1,000 steps use 512 tokens each, about 512,000 token exposures. It is only an initial experiment, not a promise of useful dialogue. The model learns from books as well as any lines in `work/brain/lines.txt`.
- The non-commercial option draws about 80% of its batches from the base corpus, including Paul's repeated lines, and 20% from the separate modern books. It is a hobby experiment with non-commercial, attribution and share-alike terms. Keep its checkpoints and outputs separate and do not treat them as cleared for commercial use.
- `python3 tools/brain/npc_data.py` prepares the labelled lines from `work/brain/lines-situations.txt` and, when its archive is present, the separate EmpatheticDialogues corpus. It does not alter either of Paul's lines files. It holds out complete character responses and uses the dialogue dataset's original validation split. Re-run it if the tokenizer or situation lines change.
- Add `--npc` to use these examples. With `--noncommercial --npc`, about 15% of batches use Paul's labelled situations, 5% use EmpatheticDialogues, and the rest use the original base and modern-book mix. Without `--noncommercial`, only Paul's situation lines are added. The original `--noncommercial` behaviour is unchanged without `--npc`. These proportions are an experiment, not a guarantee that the model will follow the labels.
- To continue a labelled line at inference, use the same prefix, for example `[Mood: Happy] [Situation: Greeting the user] -> "`. The conversation dataset uses a separate `[User] ... [Reply] ...` format. Neither format has been tested with a trained model yet.
- The script checks that the modern token files match the current tokenizer, records hashes and writes a new run directory. If `lines.txt` changes, run `python3 tools/brain/build.py` and `python3 tools/brain/noncommercial.py` before training.
- If Paul approves a run, use `python3 tools/brain/train.py --noncommercial --start`. Omitting `--noncommercial` selects the base books only. Both modes save a checkpoint, a llama2.c float32 model and provenance under `work/brain/` at the end. It also saves a numbered checkpoint every 250 steps; automatic resume is not implemented yet.
- To evaluate a checkpoint, run `python3 tools/brain/evaluate.py work/brain/runs-noncommercial/RUN/checkpoint.pt`, substituting the actual run directory. The script uses fixed prompts and fixed validation batches, and checks each source against the checkpoint's recorded hash. Numbered checkpoints work too. It skips a source when matching validation data is unavailable. Compare scores between models only when the source and tokenizer match. Its samples are not a full assessment of personality or quality.

## Tools and validation

PyTorch 2.15.0 and NumPy are installed in `work/brain/python/`, alongside SentencePiece. Reinstall with `python3 -m pip install --target work/brain/python sentencepiece 'torch==2.15.0' numpy pypdf`. No model weights are installed by this command. Device availability can differ between environments; check the printed plan before starting.

An untrained model was checked with a synthetic forward and backward pass without an optimiser update. A randomly initialised export was also loaded by the matching llama2.c C runner with the tokenizer. This checks basic formats only, not trained output quality or all prompts. These checks did not train a model.

The corpus cleaner is heuristic and has not been proofread line by line. The model is experimental and may repeat unsuitable or biased language from the books. Keep the non-commercial and base outputs separate.

The non-commercial NPC dialogue data is [EmpatheticDialogues](https://github.com/facebookresearch/EmpatheticDialogues), by Hannah Rashkin, Eric Michael Smith, Margaret Li and Y-Lan Boureau, [CC BY-NC 4.0](https://creativecommons.org/licenses/by-nc/4.0/). The original archive stays in `work/brain/noncommercial/datasets/`. The preparation script checks its published SHA-256 and pairs consecutive utterances within each conversation; it replaces the dataset's `_comma_` markers. The material concerns human experiences and has not been individually reviewed for game suitability. Its use remains non-commercial.
