# tzsh -b (#421): a loop that makes no syscalls, to be killed.
echo spin > /sub.out
while true; do
    :
done
