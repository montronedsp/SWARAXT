from pathlib import Path
import sys
repo = Path(sys.argv[1]) if len(sys.argv)>1 else Path.cwd()
p = repo / 'Source/Engine/Filter/Circuit/Ir3109BoardCore.h'
s = p.read_text()
fp = """#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
"""
def change(text, header):
    marker = header + ' {\n'
    assert text.count(marker) == 1, header
    return text.replace(marker, marker + fp)

# These are the board operations with a multiply and add or subtract
# in one expression. Keep the rounding boundary local to each function.
for header in ('    void advanceControls(double seconds) noexcept',
               '    float process(float input, int iterations) noexcept',
               '    void advanceControlSample() noexcept'):
    s = change(s, header)
s = s.replace('    float process(float input, int iterations) noexcept {\n'+fp,
'''    float process(float input, int iterations) noexcept {
        // Match the separate multiply/add rounding used by the other native
        // builds. A one-bit board difference can persist in the host blocker.
'''+fp)
for header, body in (
    ('        void prepare(double rate, double tau) noexcept', 'gain_ = 1 / (1 + 2 * rate * tau); reset();'),
    ('        double previewLow(double x) const noexcept', 'return state_ + gain_ * (x - state_);'),
    ('        double low(double x) noexcept', 'const double y = previewLow(x); state_ = 2 * y - state_; return y;'),
):
    marker=header+' { '+body+' }\n'
    assert s.count(marker)==1
    s=s.replace(marker,header+' {\n'+fp+'            '+body+'\n        }\n')
p.write_bytes(s.encode())

p = repo / 'Tests/Filter/Ir3109SolverReference.h'
s = p.read_text()
for header in (
    '        double feedback(double x) const noexcept',
    '        double evaluate(double x, double* derivative = nullptr) const noexcept',
    '    static Equation prepare(Core board, float input) noexcept',
    '    static double fixed(const Equation& equation, int budget, double tolerance = 1.e-9) noexcept',
    '    static float commit(Core& board, const Equation& equation, double estimate, double* raw = nullptr) noexcept',
):
    s = change(s,header)
p.write_bytes(s.encode())
