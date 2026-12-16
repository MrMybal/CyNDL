# Build the CyNDL manual

Use Node.js 22+ and a built [CyDoc](https://github.com/MrMybal/CyDoc) 0.2.0 checkout with its dependencies installed. From the CyNDL root, run the following commands. Adjust the relative path to that checkout if needed.

```sh
node .CyDocBuild/build.mjs ../CyDoc
```

Edit `manual/en`, update its revision, then translate the same page IDs and anchors under `manual/fr` and match `sourceRevision`. Keep the two original renderings and the reader notices under `assets`. Distribute the entire `Documentation` directory. The reader runs locally through `Documentation/Documentation.html`.
