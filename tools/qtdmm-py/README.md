# qtdmm - Python scripts for QtDMM

Drive measurements from Python through QtDMM's SCPI server: set supplies and
generators, read meters, send results to QtDMM's window *Results*.

    pip install "git+https://github.com/qtdmm/QtDMM#subdirectory=tools/qtdmm-py"

```python
import qtdmm

with qtdmm.connect() as qd:
    psu = qd.device("SPM6103")
    psu.voltage = 3.3
    psu.output = True
    print(qd.device("UT61E").read(avg=5))
```

Documentation: [docs/user/python.md](../../docs/user/python.md).
Examples: `examples/`. Tests: `python3 -m unittest discover -s tests`.

The examples stay English; QtDMM shows their title, description, labels and
help in the user's language from the list `ScriptArgs::exampleTexts()` in
`src/service/scriptargs.cpp` (context "ScriptExamples"). A changed or new
text goes there too, then into the translations; ctest `script_runner`
fails while one is missing.
