Final results: final-entry/ (actual worker-entry timestamps), 18 runs.
FIFO ordinary user regression: final/fifo-smoke-*.log (4 runs).
Production build: root-clean-build.log and root-rr-hello.log.
Audit: review.log; full explanation: docs/parts/challenge1-scheduler-comparison.md.

Development records retained:
pilot/ used too little work to span an RR quantum; host assertion failed.
pilot2/ calibrated work passed one sample of each configuration.
final/ completed 3 repetitions but first timestamp was at dispatch.
final-entry/ remeasured all configurations at actual worker entry; use these data.
Do not combine the different timestamp definitions into one sample set.
All QEMU completion stops were initiated by the host after the success marker.
