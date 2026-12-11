# tzsh -b (#421): count to $1 and write the result.  On the S3 this runs on
# the second core; python/test_subcore.py compares it with the main core.
i=0
while [ $i -lt $1 ]; do
    i=$((i + 1))
done
echo "count $i [$1]" > /sub.out
