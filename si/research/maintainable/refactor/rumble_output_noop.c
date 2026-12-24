/* Original SI local output ABI: RTS, no peripheral or physical motor. */
unsigned rumble_output_noop_native(unsigned left, unsigned right) {
    (void)right;
    return left;
}
