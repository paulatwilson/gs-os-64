# Little Code Person: training preparation

Two 1,000-step models have been trained. The first, before the latest books and lines, ran on the Mac GPU in 33 seconds and gave muddled replies. The second used the updated corpus and ran on the Mac GPU in 47.3 seconds. Its reported validation loss was 5.517, averaged over ten randomly sampled batches. A few sampled completions were shorter and more character-like than the first model's, but still included muddled phrases. This small sample does not establish an overall improvement. The small Llama-style model is initialised from random numbers. It uses a 4,000-piece tokenizer and contains 2,539,200 parameters. A float32 llama2.c model and tokenizer are about 10.2 MB together; the checkpoint and training software are much larger and stay in `work/brain/`.

The model and export code under `tools/brain/llama2c/` is from [llama2.c](https://github.com/karpathy/llama2.c), commit `350e04fe35433e6d2941dce5a1f53308f87058eb`, MIT licence; see the included licence. No pre-trained model is downloaded or used.

## Check before starting

- `python3 tools/brain/train.py --noncommercial` prints a plan without training.
- The proposed 1,000 steps use 512 tokens each, about 512,000 token exposures. It is only an initial experiment, not a promise of useful dialogue. The model learns from books as well as any lines in `work/brain/lines.txt`.
- The non-commercial option draws about 80% of its batches from the base corpus, including Paul's repeated lines, and 20% from the separate modern books. It is a hobby experiment with non-commercial, attribution and share-alike terms. Keep its checkpoints and outputs separate and do not treat them as cleared for commercial use.
- The script checks that the modern token files match the current tokenizer, records hashes and writes a new run directory. If `lines.txt` changes, run `python3 tools/brain/build.py` and `python3 tools/brain/noncommercial.py` before training.
- If Paul approves a run, use `python3 tools/brain/train.py --noncommercial --start`. Omitting `--noncommercial` selects the base books only. Both modes save a checkpoint, a llama2.c float32 model and provenance under `work/brain/` at the end. It also saves a numbered checkpoint every 250 steps; automatic resume is not implemented yet.

## Tools and validation

PyTorch 2.15.0 and NumPy are installed in `work/brain/python/`, alongside SentencePiece. Reinstall with `python3 -m pip install --target work/brain/python sentencepiece 'torch==2.15.0' numpy pypdf`. No model weights are installed by this command. Device availability can differ between environments; check the printed plan before starting.

An untrained model was checked with a synthetic forward and backward pass without an optimiser update. A randomly initialised export was also loaded by the matching llama2.c C runner with the tokenizer. This checks basic formats only, not trained output quality or all prompts. These checks did not train a model.

The corpus cleaner is heuristic and has not been proofread line by line. The model is experimental and may repeat unsuitable or biased language from the books. Keep the non-commercial and base outputs separate.
