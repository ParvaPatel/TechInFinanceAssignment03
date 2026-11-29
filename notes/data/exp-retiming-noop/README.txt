NOT A RESULT. synth_ecp5 -retime on the final design gave every count identical to
make timing (29.85 MHz, 24,907 cells, 9,927 flip-flops), because Yosys 0.70's
synth_ecp5 wraps synth_lattice, which has no -retime option: the flag was accepted
silently and ignored. See exp-retiming-dff for the real retiming run (-dff).
