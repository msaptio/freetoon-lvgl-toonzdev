/* pwa_fr.c - custom edition: French for the browser pages on :10081.
 *
 * The pages in pwa_server.c are built from Dutch (and a few English) HTML
 * literals. Rather than wrapping every literal (which would conflict with
 * each upstream release), the finished HTML response is translated on the
 * way out when the Toon runs in French (language=2): text between tags and
 * the placeholder / title attributes are looked up in the table below.
 *
 *   - a text node that is exactly an entry (after trimming) is replaced;
 *   - otherwise entries that contain a space are replaced where they occur
 *     inside the text (longest first), so sentences built with %s still
 *     translate around the inserted values;
 *   - single words are only replaced as a whole node ("Aan", "Uit", ...),
 *     never inside other words.
 *
 * Entries are written as the HTML is emitted (entities such as &gt; kept).
 * No em dash, no ellipsis character (house style).
 */
#include "pwa_fr.h"
#include "settings.h"
#include "i18n.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { const char * from; const char * to; } pwa_fr_entry_t;

static const pwa_fr_entry_t PWA_FR[] = {
    /* ---- login / set password (English upstream) ---- */
    { "freetoon login", "FreeToon - connexion" },
    { "Username", "Nom d'utilisateur" },
    { "Password", "Mot de passe" },
    { "Sign in", "Se connecter" },
    { "Wrong username or password.", "Nom d'utilisateur ou mot de passe incorrect." },
    { "freetoon \xe2\x80\x94 set password", "FreeToon - d\xc3\xa9" "finir le mot de passe" },
    { "Set a password", "D\xc3\xa9" "finir un mot de passe" },
    { "Web access is enabled but no password is set yet. Choose one now to continue. You can change it later in Settings &rarr; Web Access.",
      "L'acc\xc3\xa8s web est activ\xc3\xa9 mais aucun mot de passe n'est encore d\xc3\xa9" "fini. Choisissez-en un maintenant pour continuer. Vous pourrez le modifier plus tard dans Param\xc3\xa8tres &rarr; Acc\xc3\xa8s web." },
    { "Password (min 8 chars)", "Mot de passe (8 caract\xc3\xa8res min.)" },
    { "Confirm", "Confirmer" },
    { "Save &amp; sign in", "Enregistrer et se connecter" },
    { "A password is already set. Change it in Settings -> Web Access.", "Un mot de passe est d\xc3\xa9j\xc3\xa0 d\xc3\xa9" "fini. Modifiez-le dans Param\xc3\xa8tres > Acc\xc3\xa8s web." },
    { "Username may only contain letters, digits and . _ - @", "Le nom d'utilisateur ne peut contenir que des lettres, des chiffres et . _ - @" },
    { "Password must be at least 8 characters.", "Le mot de passe doit compter au moins 8 caract\xc3\xa8res." },
    { "Passwords don't match.", "Les mots de passe ne correspondent pas." },

    /* ---- common ---- */
    { "&larr; Terug naar Toon", "&larr; Retour au Toon" },
    { "Status:", "\xc3\x89tat :" },
    { "Opslaan", "Enregistrer" },
    { "Opgeslagen.", "Enregistr\xc3\xa9." },
    { "Uit.", "D\xc3\xa9sactiv\xc3\xa9." },
    { "Aan", "Allumer" },
    { "Uit", "\xc3\x89teindre" },
    { "Annuleren", "Annuler" },
    { "Verwijderen", "Supprimer" },
    { "Bewerken", "Modifier" },
    { "Bekijken", "Afficher" },
    { "Download", "T\xc3\xa9l\xc3\xa9" "charger" },
    { "Niets opgeslagen.", "Rien n'a \xc3\xa9t\xc3\xa9 enregistr\xc3\xa9." },
    { "(ingesteld - leeg laten om te houden)", "(d\xc3\xa9" "fini - laisser vide pour conserver)" },
    { "Bron:", "Source :" },
    { "Nu:", "Maintenant :" },

    /* ---- /logs ---- */
    { "FreeToon Logs", "Journaux FreeToon" },
    { "Logfiles direct vanuit het geheugen (max. 256 KB per bestand):", "Journaux lus directement en m\xc3\xa9moire (256 Ko max. par fichier) :" },
    { "Apps uit de Marketplace:", "Applications de la Marketplace :" },
    { "Diagnose voor support: processen, OT Bridge, ketelstatus en de laatste ketelregels uit de logs, zonder wachtwoorden. Werkt ook onder de Eneco-software:",
      "Diagnostic pour le support : processus, OT Bridge, \xc3\xa9tat de la chaudi\xc3\xa8re et derni\xc3\xa8res lignes chaudi\xc3\xa8re des journaux, sans mots de passe. Fonctionne aussi sous le logiciel Eneco :" },
    { "(elke minuut ververst).", "(actualis\xc3\xa9 chaque minute)." },
    { "Bezig met starten (happ_thermstat herstart, max. 1 minuut)...", "D\xc3\xa9marrage en cours (red\xc3\xa9marrage de happ_thermstat, 1 minute max.)..." },
    { "Loopt nog", "En cours" },
    { "Fout: ", "Erreur : " },
    { "http://&lt;ip-van-de-toon&gt;/freetoon-diag.txt", "http://&lt;ip-du-toon&gt;/freetoon-diag.txt" },
    { "http://&lt;ip-van-de-toon&gt;/freetoon-ketellog.txt", "http://&lt;ip-du-toon&gt;/freetoon-ketellog.txt" },
    { "Gestopt, log", "Arr\xc3\xaat\xc3\xa9, journal" },
    { "Ketel-log voor support: legt 60 minuten vast wat de thermostaat via de seri&euml;le lijn met de ketelmodule uitwisselt, ook na wisselen naar de Eneco-software",
      "Journal chaudi\xc3\xa8re pour le support : enregistre pendant 60 minutes ce que le thermostat \xc3\xa9" "change avec le module chaudi\xc3\xa8re par la liaison s\xc3\xa9rie, m\xc3\xaame apr\xc3\xa8s un passage au logiciel Eneco" },
    { "Starten herstart happ_thermstat even.", "Le d\xc3\xa9marrage red\xc3\xa9marre bri\xc3\xa8vement happ_thermstat." },
    { "Starten (60 min)", "D\xc3\xa9marrer (60 min)" },
    { "Koppelingen:", "Liaisons :" },
    { "Homey (adres en API-sleutel)", "Homey (adresse et cl\xc3\xa9 API)" },
    { "Zonnepanelen (omvormer)", "Panneaux solaires (onduleur)" },
    { "Schakelschema", "Programmation horaire" },

    /* ---- /homey ---- */
    { "FreeToon - Homey", "FreeToon - Homey" },
    { "Verbonden:", "Connect\xc3\xa9 :" },
    { " apparaten, ", " appareils, " },
    { "s geleden bijgewerkt).", " s, derni\xc3\xa8re mise \xc3\xa0 jour)." },
    { "API-sleutel geweigerd (verkeerde sleutel of te weinig rechten).", "Cl\xc3\xa9 API refus\xc3\xa9" "e (mauvaise cl\xc3\xa9 ou droits insuffisants)." },
    { "Geen verbinding - controleer het adres.", "Pas de connexion - v\xc3\xa9rifiez l'adresse." },
    { "Onverwacht antwoord - is dit een Homey Pro?", "R\xc3\xa9ponse inattendue - est-ce bien un Homey Pro ?" },
    { "Verbinden...", "Connexion..." },
    { "Adres en API-sleutel van een Homey Pro (2023). Een API-sleutel maak je in de Homey web-app (my.homey.app) &gt; Instellingen &gt; API-sleutels, met de rechten: apparaten bekijken en bedienen, zones bekijken, flows bekijken en starten.",
      "Adresse et cl\xc3\xa9 API d'un Homey Pro (2023). Une cl\xc3\xa9 API se cr\xc3\xa9" "e dans l'app web Homey (my.homey.app) &gt; Param\xc3\xa8tres &gt; Cl\xc3\xa9s API, avec les droits : voir et commander les appareils, voir les zones, voir et lancer les flows." },
    { "Adres (ip of ip:poort)", "Adresse (ip ou ip:port)" },
    { "API-sleutel", "Cl\xc3\xa9 API" },
    { "Opslaan + verbinden", "Enregistrer + connecter" },
    { "Ongeldig adres: alleen letters, cijfers en . : - _ / [ ].", "Adresse invalide : uniquement lettres, chiffres et . : - _ / [ ]." },
    { "Vul bij een nieuw adres ook de API-sleutel opnieuw in.", "Avec une nouvelle adresse, saisissez aussi \xc3\xa0 nouveau la cl\xc3\xa9 API." },
    { "Dit is geen geldige API-sleutel (alleen letters, cijfers en : . _ -).", "Cl\xc3\xa9 API invalide (uniquement lettres, chiffres et : . _ -)." },

    /* ---- /ha ---- */
    { "Aan, maar adres of sleutel ontbreekt.", "Activ\xc3\xa9, mais l'adresse ou la cl\xc3\xa9 manque." },
    { "Verbonden met Home Assistant (zojuist getest).", "Connect\xc3\xa9 \xc3\xa0 Home Assistant (test\xc3\xa9 \xc3\xa0 l'instant)." },
    { "Verbonden met Home Assistant.", "Connect\xc3\xa9 \xc3\xa0 Home Assistant." },
    { "Aan, maar (nog) niet verbonden.", "Activ\xc3\xa9, mais pas (encore) connect\xc3\xa9." },
    { "Adres van Home Assistant en een sleutel (long-lived access token). Een sleutel maak je in Home Assistant via je profiel (linksonder) &gt; Beveiliging &gt; Langdurige toegangstokens &gt; Token aanmaken. Kopieer de hele sleutel en plak hem hieronder. Bij Opslaan wordt de verbinding eerst getest; alleen als die werkt, wordt er iets opgeslagen.",
      "Adresse de Home Assistant et une cl\xc3\xa9 (long-lived access token). La cl\xc3\xa9 se cr\xc3\xa9" "e dans Home Assistant via votre profil (en bas \xc3\xa0 gauche) &gt; S\xc3\xa9" "curit\xc3\xa9 &gt; Jetons d'acc\xc3\xa8s longue dur\xc3\xa9" "e &gt; Cr\xc3\xa9" "er un jeton. Copiez la cl\xc3\xa9 enti\xc3\xa8re et collez-la ci-dessous. \xc3\x80 l'enregistrement, la connexion est d'abord test\xc3\xa9" "e ; rien n'est enregistr\xc3\xa9 si elle ne fonctionne pas." },
    { "Home Assistant aan", "Home Assistant activ\xc3\xa9" },
    { "Adres (ip:poort, of https://naam:poort)", "Adresse (ip:port, ou https://nom:port)" },
    { "Sleutel (token)", "Cl\xc3\xa9 (jeton)" },
    { "Testen en opslaan", "Tester et enregistrer" },
    { "De rest van de Home Assistant-instellingen (deurbel, gordijnen, lampen) staat op de Toon onder Instellingen &gt; Home Assistant.",
      "Les autres r\xc3\xa9glages Home Assistant (sonnette, rideaux, lampes) se trouvent sur le Toon dans Param\xc3\xa8tres &gt; Home Assistant." },
    { "De sleutel kon niet worden opgeslagen. Niets opgeslagen.", "La cl\xc3\xa9 n'a pas pu \xc3\xaatre enregistr\xc3\xa9" "e. Rien n'a \xc3\xa9t\xc3\xa9 enregistr\xc3\xa9." },
    { "Verbinding getest en opgeslagen. Home Assistant is verbonden.", "Connexion test\xc3\xa9" "e et enregistr\xc3\xa9" "e. Home Assistant est connect\xc3\xa9." },
    { "Home Assistant uit, opgeslagen.", "Home Assistant d\xc3\xa9sactiv\xc3\xa9, enregistr\xc3\xa9." },

    /* ---- /client ---- */
    { "Uit: deze Toon is zelf de master of staat alleen.", "D\xc3\xa9sactiv\xc3\xa9 : ce Toon est lui-m\xc3\xaame le ma\xc3\xaetre ou fonctionne seul." },
    { "Aan, maar niet verbonden met", "Activ\xc3\xa9, mais pas connect\xc3\xa9 \xc3\xa0" },
    { "Verbonden met FreeToon-master", "Connect\xc3\xa9 au ma\xc3\xaetre FreeToon" },
    { "Verbonden met", "Connect\xc3\xa9 \xc3\xa0" },
    { "als standaard Toon (geen FreeToon, of de login klopt niet).", "comme Toon d'origine (pas FreeToon, ou la connexion est incorrecte)." },
    { "FreeToon - Clientmodus", "FreeToon - Mode client" },
    { "Clientmodus", "Mode client" },
    { "Als client toont deze Toon de thermostaat en ketel van een master-Toon en stuurt de bediening daarheen. Gebruiker en wachtwoord zijn die van Webtoegang op de master (leeg als die geen login heeft). Bij Opslaan wordt de master eerst gecontroleerd; daarna herstart de FreeToon-weergave.",
      "En mode client, ce Toon affiche le thermostat et la chaudi\xc3\xa8re d'un Toon ma\xc3\xaetre et lui envoie les commandes. L'utilisateur et le mot de passe sont ceux de l'Acc\xc3\xa8s web du ma\xc3\xaetre (vides s'il n'a pas de connexion). \xc3\x80 l'enregistrement, le ma\xc3\xaetre est d'abord v\xc3\xa9rifi\xc3\xa9 ; ensuite l'affichage FreeToon red\xc3\xa9marre." },
    { "Clientmodus aan", "Mode client activ\xc3\xa9" },
    { "IP-adres van de master", "Adresse IP du ma\xc3\xaetre" },
    { "Web-gebruiker van de master", "Utilisateur web du ma\xc3\xaetre" },
    { "Web-wachtwoord van de master", "Mot de passe web du ma\xc3\xaetre" },
    { "Master gecontroleerd en opgeslagen. De FreeToon-weergave herstart nu; vernieuw deze pagina over een halve minuut.",
      "Ma\xc3\xaetre v\xc3\xa9rifi\xc3\xa9 et enregistr\xc3\xa9. L'affichage FreeToon red\xc3\xa9marre ; actualisez cette page dans une demi-minute." },
    { "Clientmodus uit, opgeslagen. De FreeToon-weergave herstart nu.", "Mode client d\xc3\xa9sactiv\xc3\xa9, enregistr\xc3\xa9. L'affichage FreeToon red\xc3\xa9marre." },

    /* ---- /agenda ---- */
    { "Helder blauw", "Bleu vif" },
    { "Helder groen", "Vert vif" },
    { "Helder paars", "Violet vif" },
    { "Helder oranje", "Orange vif" },
    { "Automatisch", "Automatique" },
    { "naam", "nom" },
    { "Agenda staat uit.", "L'agenda est d\xc3\xa9sactiv\xc3\xa9." },
    { "Nog geen kalender ingesteld.", "Aucun calendrier d\xc3\xa9" "fini." },
    { "Geladen:", "Charg\xc3\xa9 :" },
    { "komende afspraken.", "rendez-vous \xc3\xa0 venir." },
    { "Nog niet geladen (bezig, of de link werkt niet - zie het logboek).", "Pas encore charg\xc3\xa9 (en cours, ou le lien ne fonctionne pas - voir le journal)." },
    { "FreeToon - Agenda", "FreeToon - Agenda" },
    { "De afspraken op de Toon komen uit iCal-links (.ics) en/of een Home Assistant-kalender. Een geheime iCal-link vind je bij Google Agenda onder Instellingen &gt; je agenda &gt; &quot;Geheim adres in iCal-indeling&quot;, bij Outlook.com onder Agenda delen &gt; ICS-link.",
      "Les rendez-vous du Toon viennent de liens iCal (.ics) et/ou d'un calendrier Home Assistant. Un lien iCal secret se trouve dans Google Agenda sous Param\xc3\xa8tres &gt; votre agenda &gt; &quot;Adresse secr\xc3\xa8te au format iCal&quot;, dans Outlook.com sous Partager le calendrier &gt; lien ICS." },
    { "Agenda aan", "Agenda activ\xc3\xa9" },
    { "iCal-links (.ics), &eacute;&eacute;n per regel", "Liens iCal (.ics), un par ligne" },
    { "Home Assistant-kalender (optioneel)", "Calendrier Home Assistant (facultatif)" },
    { "Melding op de Toon voor een afspraak begint", "Notification sur le Toon avant le d\xc3\xa9" "but d'un rendez-vous" },
    { "Hoeveel minuten van tevoren", "Combien de minutes avant" },
    { "Kleur per agenda (een gekleurd balkje bij elke afspraak, bij twee of meer agenda's)", "Couleur par agenda (une barre de couleur \xc3\xa0 chaque rendez-vous, \xc3\xa0 partir de deux agendas)" },
    { "Per agenda een naam en kleur (Automatisch = op volgorde). Heb je de links hierboven gewijzigd? Sla dan eerst op.",
      "Un nom et une couleur par agenda (Automatique = dans l'ordre). Vous avez modifi\xc3\xa9 les liens ci-dessus ? Enregistrez d'abord." },
    { "Het formulier was te groot en is niet opgeslagen.", "Le formulaire \xc3\xa9tait trop grand et n'a pas \xc3\xa9t\xc3\xa9 enregistr\xc3\xa9." },
    { "Een regel is geen link (begin met https://, http:// of webcal://).", "Une ligne n'est pas un lien (commencez par https://, http:// ou webcal://)." },
    { "Een link bevat een spatie of een teken dat niet in een link hoort.", "Un lien contient une espace ou un caract\xc3\xa8re interdit dans un lien." },
    { "Een link is langer dan 640 tekens.", "Un lien d\xc3\xa9passe 640 caract\xc3\xa8res." },
    { "Te veel of te lange links: samen mogen ze 1000 tekens zijn.", "Trop de liens ou liens trop longs : 1000 caract\xc3\xa8res au total maximum." },
    { "De Home Assistant-kalender heet bijvoorbeeld calendar.familie (kleine letters, cijfers, _ en .).", "Le calendrier Home Assistant s'appelle par exemple calendar.famille (minuscules, chiffres, _ et .)." },
    { "Opgeslagen. De Toon haalt de agenda nu op.", "Enregistr\xc3\xa9. Le Toon r\xc3\xa9" "cup\xc3\xa8re maintenant l'agenda." },

    /* ---- /postnl ---- */
    { "Nog geen gegevens opgehaald.", "Aucune donn\xc3\xa9" "e r\xc3\xa9" "cup\xc3\xa9r\xc3\xa9" "e pour l'instant." },
    { "Fout bij ophalen (controleer inloggegevens).", "Erreur de r\xc3\xa9" "cup\xc3\xa9ration (v\xc3\xa9rifiez les identifiants)." },
    { "Laatste update:", "Derni\xc3\xa8re mise \xc3\xa0 jour :" },
    { ". Inloggen mislukt bij:", ". Connexion \xc3\xa9" "chou\xc3\xa9" "e pour :" },
    { "PostNL &amp; DHL Pakketten", "Colis PostNL &amp; DHL" },
    { "Vul hieronder uw Mijn PostNL en/of Mijn DHL accountgegevens in, van elk maximaal twee accounts; de pakketten van alle accounts staan samen in de lijst. Laat een wachtwoord op",
      "Saisissez ci-dessous vos identifiants Mijn PostNL et/ou Mijn DHL, deux comptes maximum de chaque ; les colis de tous les comptes sont r\xc3\xa9unis dans la liste. Laissez un mot de passe sur" },
    { "staan om het huidige wachtwoord te behouden. Maak het e-mailadres leeg om een account weg te halen.", "pour conserver le mot de passe actuel. Videz l'adresse e-mail pour retirer un compte." },
    { "PostNL E-mailadres", "Adresse e-mail PostNL" },
    { "PostNL Wachtwoord", "Mot de passe PostNL" },
    { "PostNL, tweede account (optioneel)", "PostNL, deuxi\xc3\xa8me compte (facultatif)" },
    { "DHL (optioneel)", "DHL (facultatif)" },
    { "DHL E-mailadres", "Adresse e-mail DHL" },
    { "DHL Wachtwoord", "Mot de passe DHL" },
    { "DHL, tweede account (optioneel)", "DHL, deuxi\xc3\xa8me compte (facultatif)" },
    { "Opties", "Options" },
    { "Interval (min, 20-1440)", "Intervalle (min, 20-1440)" },
    { "Historie (maanden, 1-24)", "Historique (mois, 1-24)" },
    { "Eigen pakketnaam tonen (indien beschikbaar)", "Afficher le nom de colis personnalis\xc3\xa9 (si disponible)" },
    { "Pop-up melding op Toon bij nieuw pakket", "Notification sur le Toon pour un nouveau colis" },
    { "Kon instellingen niet opslaan (schrijffout).", "Impossible d'enregistrer les r\xc3\xa9glages (erreur d'\xc3\xa9" "criture)." },
    { "Opgeslagen. PostNL & DHL worden nu opnieuw opgehaald.", "Enregistr\xc3\xa9. PostNL & DHL sont r\xc3\xa9" "cup\xc3\xa9r\xc3\xa9s \xc3\xa0 nouveau." },
    { "Opgeslagen. PostNL &amp; DHL worden nu opnieuw opgehaald.", "Enregistr\xc3\xa9. PostNL &amp; DHL sont r\xc3\xa9" "cup\xc3\xa9r\xc3\xa9s \xc3\xa0 nouveau." },

    /* ---- /solar ---- */
    { "FreeToon - Zonnepanelen", "FreeToon - Panneaux solaires" },
    { "Zonnepanelen", "Panneaux solaires" },
    { "Omvormer-app (", "App onduleur (" },
    { "Zonnesensor op de meteradapter", "Capteur solaire sur l'adaptateur de mesure" },
    { "nog geen bericht van de app", "pas encore de message de l'app" },
    { "s geleden)", " s)" },
    { "Omvormer", "Onduleur" },
    { "Omvormers", "Onduleurs" },
    { "De app heeft geen instellingen.", "L'app n'a pas de r\xc3\xa9glages." },
    { "Omvormer 2 (tweede installatie)", "Onduleur 2 (deuxi\xc3\xa8me installation)" },
    { "Heb je twee installaties, bijvoorbeeld een SolarEdge en een GoodWe? Stel de tweede hier in; FreeToon telt de opbrengst van beide op. Kies hier niet dezelfde omvormer als hierboven, en geen HomeWizard kWh-meter die dezelfde panelen meet: dan telt de opbrengst dubbel.",
      "Vous avez deux installations, par exemple un SolarEdge et un GoodWe ? R\xc3\xa9glez la deuxi\xc3\xa8me ici ; FreeToon additionne la production des deux. Ne choisissez pas ici le m\xc3\xaame onduleur qu'au-dessus, ni un compteur kWh HomeWizard qui mesure les m\xc3\xaames panneaux : la production serait compt\xc3\xa9" "e deux fois." },
    { "Wil je je omvormer rechtstreeks uitlezen (Enphase, Solis, Omnik)? Installeer dan de app", "Vous voulez lire votre onduleur directement (Enphase, Solis, Omnik) ? Installez alors l'app" },
    { "via de Marketplace op de Toon. Daarna stel je hem hier in.", "via la Marketplace du Toon. Vous la r\xc3\xa9glez ensuite ici." },
    { "Geen omvormer-app ge\xc3\xafnstalleerd.", "Aucune app onduleur install\xc3\xa9" "e." },
    { "Terugkeeradres zonder gegevens.", "Adresse de retour sans donn\xc3\xa9" "es." },
    { "Kon het terugkeeradres niet aan de app doorgeven.", "Impossible de transmettre l'adresse de retour \xc3\xa0 l'app." },
    { "Toestemming ontvangen. De app koppelt nu; dit duurt hooguit een halve minuut.", "Autorisation re\xc3\xa7ue. L'app se connecte ; cela prend au plus une demi-minute." },
    { "Opgeslagen. De app leest de omvormer binnen enkele seconden opnieuw uit.", "Enregistr\xc3\xa9. L'app relit l'onduleur dans quelques secondes." },

    /* ---- /schema ---- */
    { "FreeToon - Schakelschema", "FreeToon - Programmation horaire" },
    { "Zet stekkers en lampen op vaste tijden, of bij zonsopkomst of zonsondergang, aan of uit. Ook in te stellen op de Toon: Apparaten &rarr; Schakelschema.",
      "Allume ou \xc3\xa9teint prises et lampes \xc3\xa0 heures fixes, ou au lever ou au coucher du soleil. Aussi r\xc3\xa9glable sur le Toon : Appareils &rarr; Programmation horaire." },
    { "Deze Toon is een client: het schema draait op de hoofd-Toon.", "Ce Toon est un client : la programmation tourne sur le Toon principal." },
    { "geen actieve regels", "aucune r\xc3\xa8gle active" },
    { "Volgende:", "Suivant :" },
    { "Nog geen regels.", "Aucune r\xc3\xa8gle pour l'instant." },
    { "+ Nieuwe regel", "+ Nouvelle r\xc3\xa8gle" },
    { "Nieuwe regel", "Nouvelle r\xc3\xa8gle" },
    { "Regel bewerken", "Modifier la r\xc3\xa8gle" },
    { "Apparaat", "Appareil" },
    { "(kies een apparaat)", "(choisir un appareil)" },
    { "Actie", "Action" },
    { "Moment", "Moment" },
    { "Vaste tijd", "Heure fixe" },
    { "Zonsopkomst", "Lever du soleil" },
    { "Zonsondergang", "Coucher du soleil" },
    { "Tijd (bij vaste tijd)", "Heure (si heure fixe)" },
    { "Verschuiving in minuten (bij zon, -180..180)", "D\xc3\xa9" "calage en minutes (soleil, -180..180)" },
    { "Dagen", "Jours" },
    { "ma", "lu" }, { "di", "ma" }, { "wo", "me" }, { "do", "je" }, { "vr", "ve" }, { "za", "sa" }, { "zo", "di" },
    { "Willekeurig &plusmn;20 min (elke dag anders, voor vakanties)", "Al\xc3\xa9" "atoire &plusmn;20 min (diff\xc3\xa9rent chaque jour, pour les vacances)" },
    { "Actief", "Active" },
    { "Regel niet gevonden.", "R\xc3\xa8gle introuvable." },
    { "Kies een apparaat.", "Choisissez un appareil." },
    { "Kies minstens een dag.", "Choisissez au moins un jour." },
    { "Ongeldige regel, niet opgeslagen.", "R\xc3\xa8gle invalide, non enregistr\xc3\xa9" "e." },
    { "Adres en API-sleutel van een Homey Pro (2019+/2023). Een API-sleutel maak je in de Homey web-app (my.homey.app) &gt; Instellingen &gt; API-sleutels, met de rechten: apparaten bekijken en bedienen, zones bekijken, flows bekijken en starten.",
      "Adresse et cl\xc3\xa9 API d'un Homey Pro (2019+/2023). Une cl\xc3\xa9 API se cr\xc3\xa9" "e dans l'app web Homey (my.homey.app) &gt; Param\xc3\xa8tres &gt; Cl\xc3\xa9s API, avec les droits : voir et commander les appareils, voir les zones, voir et lancer les flows." },
    { "Oudere Homey (Early 2016/2018, zonder API-sleutel)",
      "Homey plus ancien (Early 2016/2018, sans cl\xc3\xa9 API)" },
    { "Gebruik",
      "Utilisez" },
    { "op een pc met Homey CLI om onderstaande twee waarden eenmalig op te halen; FreeToon vernieuwt de 24-uurs sessie daarna automatisch.",
      "sur un PC avec Homey CLI pour r\xc3\xa9" "cup\xc3\xa9rer une seule fois les deux valeurs ci-dessous ; FreeToon renouvelle ensuite automatiquement la session de 24 heures." },
    { "24 hex tekens",
      "24 caract\xc3\xa8res hexad\xc3\xa9" "cimaux" },
    { "Vernieuwsleutel (refresh token)",
      "Cl\xc3\xa9 de renouvellement (refresh token)" },
    { "API key",
      "Cl\xc3\xa9 API" },
};
#define N_ENTRIES (sizeof PWA_FR / sizeof PWA_FR[0])

/* entries with a space, longest first, for the in-text pass */
static const pwa_fr_entry_t * g_multi[N_ENTRIES];
static size_t g_nmulti;
static volatile int g_ready;

static int by_len_desc(const void * a, const void * b) {
    size_t la = strlen((*(const pwa_fr_entry_t * const *)a)->from);
    size_t lb = strlen((*(const pwa_fr_entry_t * const *)b)->from);
    return la < lb ? 1 : la > lb ? -1 : 0;
}

static void build(void) {
    if (__atomic_load_n(&g_ready, __ATOMIC_ACQUIRE)) return;
    size_t n = 0;
    static const pwa_fr_entry_t * tmp[N_ENTRIES];
    for (size_t i = 0; i < N_ENTRIES; i++)
        if (strchr(PWA_FR[i].from, ' ')) tmp[n++] = &PWA_FR[i];
    qsort(tmp, n, sizeof tmp[0], by_len_desc);
    for (size_t i = 0; i < n; i++) g_multi[i] = tmp[i];
    g_nmulti = n;
    __atomic_store_n(&g_ready, 1, __ATOMIC_RELEASE);
}

/* growing output buffer */
typedef struct { char * p; size_t n, cap; int bad; } obuf_t;

static void put(obuf_t * o, const char * s, size_t n) {
    if (o->bad || !n) return;
    if (o->n + n + 1 > o->cap) {
        size_t c = o->cap ? o->cap : 4096;
        while (o->n + n + 1 > c) c *= 2;
        char * q = realloc(o->p, c);
        if (!q) { o->bad = 1; return; }
        o->p = q; o->cap = c;
    }
    memcpy(o->p + o->n, s, n);
    o->n += n;
    o->p[o->n] = 0;
}

static int is_ws(char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }

/* translate one text node / attribute value */
static void tr_node(obuf_t * o, const char * s, size_t n) {
    size_t a = 0, b = n;
    while (a < b && is_ws(s[a])) a++;
    while (b > a && is_ws(s[b - 1])) b--;
    if (a == b) { put(o, s, n); return; }
    /* whole-node match */
    for (size_t i = 0; i < N_ENTRIES; i++) {
        const char * f = PWA_FR[i].from;
        if (strlen(f) == b - a && !memcmp(f, s + a, b - a)) {
            put(o, s, a);
            put(o, PWA_FR[i].to, strlen(PWA_FR[i].to));
            put(o, s + b, n - b);
            return;
        }
    }
    /* phrases inside the text */
    size_t i = 0, run = 0;
    while (i < n) {
        const pwa_fr_entry_t * hit = NULL;
        for (size_t k = 0; k < g_nmulti; k++) {
            const char * f = g_multi[k]->from;
            size_t fl = strlen(f);
            if (f[0] == s[i] && fl <= n - i && !memcmp(f, s + i, fl)) { hit = g_multi[k]; break; }
        }
        if (hit) {
            put(o, s + run, i - run);
            put(o, hit->to, strlen(hit->to));
            i += strlen(hit->from);
            run = i;
        } else i++;
    }
    put(o, s + run, n - run);
}

/* copy one tag, translating placeholder="..." and title="..." */
static void tr_tag(obuf_t * o, const char * s, size_t n) {
    size_t i = 0, run = 0;
    while (i < n) {
        const char * at = NULL;
        if (n - i > 13 && !memcmp(s + i, "placeholder=\"", 13)) at = s + i + 13;
        else if (n - i > 7 && !memcmp(s + i, "title=\"", 7) && i && is_ws(s[i - 1])) at = s + i + 7;
        if (at) {
            const char * e = memchr(at, '"', (size_t)(s + n - at));
            if (e) {
                put(o, s + run, (size_t)(at - (s + run)));
                tr_node(o, at, (size_t)(e - at));
                i = (size_t)(e - s);
                run = i;
                continue;
            }
        }
        i++;
    }
    put(o, s + run, n - run);
}

static int ci_prefix(const char * s, size_t n, const char * p) {
    size_t l = strlen(p);
    if (n < l) return 0;
    for (size_t i = 0; i < l; i++) {
        char c = s[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != p[i]) return 0;
    }
    return 1;
}

static void tr_html(obuf_t * o, const char * s, size_t n) {
    size_t i = 0;
    int raw = 0;                         /* inside <script> / <style> */
    while (i < n) {
        if (s[i] == '<') {
            const char * e = memchr(s + i, '>', n - i);
            size_t tl = e ? (size_t)(e - (s + i)) + 1 : n - i;
            if (raw) {
                if (ci_prefix(s + i, tl, "</script") || ci_prefix(s + i, tl, "</style")) raw = 0;
                put(o, s + i, tl);
            } else {
                if (ci_prefix(s + i, tl, "<script") || ci_prefix(s + i, tl, "<style")) raw = 1;
                tr_tag(o, s + i, tl);
            }
            i += tl;
        } else {
            const char * e = memchr(s + i, '<', n - i);
            size_t tl = e ? (size_t)(e - (s + i)) : n - i;
            if (raw) put(o, s + i, tl);
            else tr_node(o, s + i, tl);
            i += tl;
        }
    }
}

int pwa_fr_wanted(const char * path) {
    if (settings.language != LANG_FR || !path) return 0;
    static const char * const pages[] = {
        "/login", "/set-password", "/logs", "/homey", "/ha", "/client",
        "/agenda", "/postnl", "/solar", "/schema",
    };
    for (size_t i = 0; i < sizeof pages / sizeof pages[0]; i++) {
        size_t l = strlen(pages[i]);
        if (!strncmp(path, pages[i], l) && (path[l] == 0 || path[l] == '?' || path[l] == '/')) return 1;
    }
    return 0;
}

char * pwa_fr_response(const char * resp, size_t n, size_t * out_n) {
    const char * hend = NULL;
    for (size_t i = 0; i + 3 < n; i++)
        if (!memcmp(resp + i, "\r\n\r\n", 4)) { hend = resp + i + 4; break; }
    if (!hend) return NULL;
    size_t hl = (size_t)(hend - resp);
    /* only HTML with a Content-Length we can rewrite */
    int html = 0, has_len = 0;
    for (size_t i = 0; i + 9 < hl; i++) {
        if (ci_prefix(resp + i, hl - i, "content-type: text/html")) html = 1;
        if (ci_prefix(resp + i, hl - i, "content-length:")) has_len = 1;
    }
    if (!html || !has_len) return NULL;
    build();
    obuf_t body = { 0 };
    tr_html(&body, hend, n - hl);
    if (body.bad) { free(body.p); return NULL; }
    obuf_t out = { 0 };
    /* headers, with the new Content-Length */
    size_t i = 0;
    while (i < hl) {
        const char * eol = memchr(resp + i, '\n', hl - i);
        size_t ll = eol ? (size_t)(eol - (resp + i)) + 1 : hl - i;
        if (ci_prefix(resp + i, ll, "content-length:")) {
            char line[48];
            int k = snprintf(line, sizeof line, "Content-Length: %zu\r\n", body.n);
            put(&out, line, (size_t)k);
        } else put(&out, resp + i, ll);
        i += ll;
    }
    put(&out, body.p ? body.p : "", body.n);
    free(body.p);
    if (out.bad) { free(out.p); return NULL; }
    *out_n = out.n;
    return out.p;
}
