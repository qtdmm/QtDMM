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
