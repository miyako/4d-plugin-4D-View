# Brochure

Eight A4 pages in English and Japanese.

```bash
python3 docs/brochure/build.py
```

Add `--lang ja` for one edition, `--shots` to draw the pictures again and `--preview` for page images in `.build/preview`. Chrome or Chromium prints the PDF.

- `template.html` and `brochure.css`: the pages
- `strings/<lang>.json`: the text
- `images/product/` and `images/art/printed.png`: sheets and screens, all drawn by the plug-in through `tools/render_images.py`
- `images/art/`: the illustrations, generated with OpenRouter's Image API. `manifest.json` lists the model, prompt, settings and cost of each one. They are decoration: no product interface, text or logos.

The Japanese edition has not been reviewed by a native speaker.
