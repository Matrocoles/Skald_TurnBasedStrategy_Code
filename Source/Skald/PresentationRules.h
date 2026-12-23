#pragma once
#include <string_view>

namespace SkaldPresentation {
constexpr bool Center(bool SameSite, double Interval, bool Retreat) {
    return SameSite && Interval>=0 && Interval<=.36 && !Retreat;
}
constexpr bool Dragged(double DistanceSquared) { return DistanceSquared>36.; }
constexpr bool Embers(bool Settled, int Sides, int Face) {
    return Settled && Sides==6 && Face==6;
}

// Direct connection accepts DNS names or IPv4, optionally followed by a port.
constexpr bool CanJoin(std::string_view Address) {
    const auto Separator=Address.find(':');
    if (Separator!=Address.npos) {
        const auto Port=Address.substr(Separator+1);
        if (Port.empty() || Port.size()>5) return false;
        int Number=0;
        for (char C : Port) {
            if (C<'0' || C>'9') return false;
            Number=10*Number+C-'0';
        }
        if (Number<1 || Number>65535) return false;
        Address=Address.substr(0,Separator);
    }
    if (Address.empty() || Address.size()>253) return false;
    bool Numeric=true, Octets=true;
    int Count=0;
    for (;;) {
        const auto Dot=Address.find('.');
        const auto Label=Address.substr(0,Dot);
        if (Label.empty() || Label.size()>63 || Label.front()=='-' || Label.back()=='-') return false;
        int Value=0;
        for (char C : Label) {
            if (C>='0' && C<='9') {
                if (Value<=255) Value=10*Value+C-'0';
            } else if ((C>='a' && C<='z') || (C>='A' && C<='Z') || C=='-') Numeric=false;
            else return false;
        }
        ++Count;
        Octets=Octets && Label.size()<=3 && Value<=255;
        if (Dot==Address.npos) break;
        Address.remove_prefix(Dot+1);
    }
    return !Numeric || (Octets && Count==4);
}
}
