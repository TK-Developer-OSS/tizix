# tzsh -b (#421): /dev, a file, an external command and the exit code, all
# made for the second core by its proxy on the main core.
i=0
while [ $i -lt 10 ]; do
    echo 1 > /dev/gpio/4
    echo 0 > /dev/gpio/4
    i=$((i + 1))
done
ls /etc > /sub.ls
echo "dev $i" > /sub.out
exit 3
