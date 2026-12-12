# rgb.sh - esp32-rgb written in tzsh on /dev/rgb: the same arguments and checks.
#   tzsh rgb.sh R G B [PIN]     0..255 each
#   tzsh rgb.sh red|green|blue|yellow|cyan|magenta|white [PIN]   at 20/255
#   tzsh rgb.sh off [PIN]
# PIN defaults to the board's LED (16 on the 32E, 48 on the S3).
# A demo of /dev/rgb (#419): the script only turns the arguments into
# numbers; esp32d, behind /dev/rgb, makes the WS2812 pulses.
a=$#
if [ $a -ge 3 ] && [ "$1" = "$(($1 + 0))" ] && [ "$2" = "$(($2 + 0))" ] && [ "$3" = "$(($3 + 0))" ]; then
    r=$1; g=$2; b=$3; p=$4
elif [ $a -ge 1 ]; then
    p=$2
    case $1 in
    red) r=20; g=0; b=0 ;;
    green) r=0; g=20; b=0 ;;
    blue) r=0; g=0; b=20 ;;
    yellow) r=20; g=20; b=0 ;;
    cyan) r=0; g=20; b=20 ;;
    magenta) r=20; g=0; b=20 ;;
    white) r=20; g=20; b=20 ;;
    off) r=0; g=0; b=0 ;;
    *) echo "rgb: usage: rgb R G B [PIN] | red|green|blue|yellow|cyan|magenta|white|off [PIN]"; exit 1 ;;
    esac
else
    echo "rgb: usage: rgb R G B [PIN] | red|green|blue|yellow|cyan|magenta|white|off [PIN]"; exit 1
fi
if [ $r -gt 255 ] || [ $g -gt 255 ] || [ $b -gt 255 ] || [ $r -lt 0 ] || [ $g -lt 0 ] || [ $b -lt 0 ]; then
    echo "rgb: R G B must be 0..255"; exit 1
fi
echo $r $g $b $p > /dev/rgb
