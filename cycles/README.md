# Vehicle drive cycles

Start `avas-vehicle` on the guest. Then run this command in another shell.

```sh
./avas-vehicle --replay smoke.txt
```

Each row gives the hold in milliseconds, speed in thousandths of km/h,
gear, pedal in thousandths, and ready flag. Separate fields with spaces
or tabs. Blank lines and lines starting with `#` are ignored.

- Hold is a positive whole number.
- Speed is a nonnegative whole number. Direction comes from the gear.
- Gear is `park`, `drive`, `reverse`, or `neutral`.
- Pedal is 0 through 1000. Ready is 0 or 1.

Playback writes one record to `/dev/vehicle` at the start of each row,
then waits for the hold. A bad row stops playback and leaves the last
accepted sample in place. A reader marks the last sample old after one
second without an accepted write. Split a longer hold into repeated rows
if you want the sample to stay fresh.

The page can write the same 24 byte record defined in `include/avas_msgs.h`.
The service supplies the timestamp and clears the reserved bytes.
