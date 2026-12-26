#!/bin/sh
# the nili compiler is written in nili, so building it takes a nili that already runs. this fetches the released
# one named here into build/boot and checks its sha256.
# every release moves this one to it
version=0.7.7
name=nili-v$version
case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) base=$name-linux-x86_64; file=$base.tar.gz; sum=0539637d21197476f3b92173a1584f6f4b83689f6c95dfd0da3b23c1d34450b9 ;;
    Linux-aarch64) base=$name-linux-arm64; file=$base.tar.gz; sum=71f788c596ab07bd01cfc29ea6ea7923b6ec32801960842bfac639b228794ffb ;;
    Darwin-arm64) base=$name-macos-arm64; file=$base.tar.gz; sum=e76bef8ae91c71ce4b2fa72b6ce95ba35f233dbbd52da731efac835f19259467 ;;
    *_NT-*-x86_64) base=$name-windows-x86_64; file=$base.zip; sum=21a66a3b8a164c46bcfe02d6595524179d3f6b089c09a467d89279106e2ad11d ;;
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
