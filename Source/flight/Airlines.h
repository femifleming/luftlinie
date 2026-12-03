// ICAO airline designators -> IATA code and name (the callsign's first three letters), for the flight page.
#pragma once
#include <string>

namespace ll
{
struct Airline { const char* icao; const char* iata; const char* name; };
inline const Airline kAirlines[] = {
    { "AAL", "AA", "American Airlines" }, { "ACA", "AC", "Air Canada" }, { "AFR", "AF", "Air France" },
    { "AIC", "AI", "Air India" }, { "AMX", "AM", "Aeromexico" }, { "ANA", "NH", "All Nippon Airways" },
    { "ANZ", "NZ", "Air New Zealand" }, { "ASA", "AS", "Alaska Airlines" }, { "AUA", "OS", "Austrian Airlines" },
    { "AZA", "AZ", "ITA Airways" }, { "ITY", "AZ", "ITA Airways" }, { "BAW", "BA", "British Airways" },
    { "BEL", "SN", "Brussels Airlines" }, { "CAL", "CI", "China Airlines" }, { "CCA", "CA", "Air China" },
    { "CES", "MU", "China Eastern" }, { "CSN", "CZ", "China Southern" }, { "CPA", "CX", "Cathay Pacific" },
    { "CFG", "DE", "Condor" }, { "DAL", "DL", "Delta Air Lines" }, { "DLH", "LH", "Lufthansa" },
    { "EIN", "EI", "Aer Lingus" }, { "ELY", "LY", "El Al" }, { "ETD", "EY", "Etihad Airways" },
    { "ETH", "ET", "Ethiopian Airlines" }, { "EVA", "BR", "EVA Air" }, { "EWG", "EW", "Eurowings" },
    { "EZY", "U2", "easyJet" }, { "EJU", "EC", "easyJet Europe" }, { "EZS", "DS", "easyJet Switzerland" },
    { "FIN", "AY", "Finnair" }, { "GIA", "GA", "Garuda Indonesia" }, { "IBE", "IB", "Iberia" },
    { "ICE", "FI", "Icelandair" }, { "JAL", "JL", "Japan Airlines" }, { "JBU", "B6", "JetBlue" },
    { "KAL", "KE", "Korean Air" }, { "KLM", "KL", "KLM" }, { "LOT", "LO", "LOT Polish Airlines" },
    { "MAS", "MH", "Malaysia Airlines" }, { "MSR", "MS", "EgyptAir" }, { "NAX", "DY", "Norwegian" },
    { "NOZ", "DY", "Norwegian" }, { "QFA", "QF", "Qantas" }, { "QTR", "QR", "Qatar Airways" },
    { "RAM", "AT", "Royal Air Maroc" }, { "RYR", "FR", "Ryanair" }, { "RUK", "RK", "Ryanair UK" },
    { "SAS", "SK", "SAS" }, { "SIA", "SQ", "Singapore Airlines" }, { "SWA", "WN", "Southwest Airlines" },
    { "SWR", "LX", "Swiss" }, { "TAP", "TP", "TAP Air Portugal" }, { "THA", "TG", "Thai Airways" },
    { "THY", "TK", "Turkish Airlines" }, { "UAE", "EK", "Emirates" }, { "UAL", "UA", "United Airlines" },
    { "VIR", "VS", "Virgin Atlantic" }, { "VLG", "VY", "Vueling" }, { "WZZ", "W6", "Wizz Air" },
    { "WUK", "W9", "Wizz Air UK" }, { "WMT", "W4", "Wizz Air Malta" }, { "TOM", "BY", "TUI Airways" },
    { "TUI", "X3", "TUIfly" }, { "TRA", "HV", "Transavia" }, { "TVF", "TO", "Transavia France" },
    { "SVA", "SV", "Saudia" }, { "PIA", "PK", "Pakistan International" }, { "OMA", "WY", "Oman Air" },
    { "GFA", "GF", "Gulf Air" }, { "KAC", "KU", "Kuwait Airways" }, { "RJA", "RJ", "Royal Jordanian" },
    { "MEA", "ME", "Middle East Airlines" }, { "SAA", "SA", "South African Airways" }, { "KQA", "KQ", "Kenya Airways" },
    { "AVA", "AV", "Avianca" }, { "LAN", "LA", "LATAM" }, { "TAM", "JJ", "LATAM Brasil" }, { "GLO", "G3", "Gol" },
    { "AZU", "AD", "Azul" }, { "CMP", "CM", "Copa Airlines" }, { "WJA", "WS", "WestJet" }, { "TSC", "TS", "Air Transat" },
    { "FFT", "F9", "Frontier" }, { "NKS", "NK", "Spirit" }, { "HAL", "HA", "Hawaiian Airlines" }, { "SKW", "OO", "SkyWest" },
    { "ENY", "MQ", "Envoy" }, { "RPA", "YX", "Republic Airways" }, { "JIA", "OH", "PSA Airlines" },
    { "LOG", "LM", "Loganair" }, { "BEE", "BE", "Flybe" }, { "SHT", "BA", "British Airways Shuttle" },
    { "CFE", "BA", "BA CityFlyer" }, { "EXS", "LS", "Jet2" }, { "AEE", "A3", "Aegean Airlines" },
    { "CTN", "OU", "Croatia Airlines" }, { "ROT", "RO", "TAROM" }, { "LGL", "LG", "Luxair" }, { "AEA", "UX", "Air Europa" },
    { "BTI", "BT", "airBaltic" }, { "AFL", "SU", "Aeroflot" }, { "PGT", "PC", "Pegasus" }, { "SXS", "XQ", "SunExpress" },
    { "IGO", "6E", "IndiGo" }, { "VTI", "UK", "Vistara" }, { "CSC", "3U", "Sichuan Airlines" }, { "CHH", "HU", "Hainan Airlines" },
    { "HVN", "VN", "Vietnam Airlines" }, { "PAL", "PR", "Philippine Airlines" }, { "VOZ", "VA", "Virgin Australia" },
    { "JST", "JQ", "Jetstar" }, { "AXM", "AK", "AirAsia" }, { "SJX", "JX", "Starlux" },
    { "FDX", "FX", "FedEx" }, { "UPS", "5X", "UPS Airlines" }, { "GTI", "5Y", "Atlas Air" }, { "CLX", "CV", "Cargolux" },
    { "BOX", "3S", "AeroLogic" }, { "DHK", "D0", "DHL Air" }, { "BCS", "QY", "European Air Transport" },
    { "ABW", "RU", "AirBridgeCargo" }, { "CKS", "K4", "Kalitta Air" }, { "NCA", "KZ", "Nippon Cargo" },
    { "RCH", "", "US Air Force (Reach)" }, { "RRR", "", "Royal Air Force" }, { "NJE", "", "NetJets Europe" },
    { "EJA", "", "NetJets" }, { "VJT", "", "VistaJet" }, { "GAF", "", "German Air Force" },
};

inline const Airline* airlineFor (const std::string& callsign)
{
    if (callsign.size() < 4) return nullptr;
    const auto p = callsign.substr (0, 3);
    for (const auto& a : kAirlines) if (p == a.icao) return &a;
    return nullptr;
}
// "BAW7" -> "BA 7", "JAL44" -> "JL 44"
inline std::string flightNumber (const std::string& callsign)
{
    const auto* a = airlineFor (callsign);
    if (a == nullptr || ! *a->iata) return callsign;
    return std::string (a->iata) + " " + callsign.substr (3);
}
}
