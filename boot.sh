#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.5
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=e48fdec11fc206d3b3fd77968e5e74cce2d1b012552eeb449a16e2b967a990a4 ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=648f12dbef3c9cd123d4dc71d7f76affc6651f7a53faa8161a82abbbc7dea46c ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=1ea7095402c1b10c82949ed0e1abaed5663d5115350ac69eb0c0ff5c8e2eada4 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=f2db84cc740c96749c766551c79bb75d3f6ae2be479578d75db3b7f2ec184e04 ;;
    *)
        echo "there is no nili $version release for this system to start from. build one from the v0.3.0 tag, which" >&2
        echo "still has a compiler in c, build each tag after it with the one before up to v$version, and pass it:" >&2
        echo "make NILI=/path/to/nili" >&2
        exit 1 ;;
esac

dir=build/boot
mkdir -p $dir
curl -fsSL --retry 3 -o "$dir/$file" "https://github.com/nili-lang/nili/releases/download/v$version/$file" || {
    echo "cannot download $file. with a nili at hand: make NILI=/path/to/nili" >&2
    exit 1
}
if command -v sha256sum > /dev/null; then
    got=$(sha256sum < "$dir/$file")
else
    got=$(shasum -a 256 < "$dir/$file")
fi
if [ "${got%% *}" != "$sum" ]; then
    echo "$file is not the file that was released, its sha256 is ${got%% *}" >&2
    rm "$dir/$file"
    exit 1
fi
case $file in
    *.zip) unzip -qo "$dir/$file" -d $dir ;;
    *) tar xzf "$dir/$file" -C $dir ;;
esac
mv -f "$dir/$base"/nili* $dir/
