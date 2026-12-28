import QtQuick
import QtTest
import "../../qml/logic/booklookup.js" as Lookup

Item {
    TestCase {
        name: "BookLookup"

        function read(name) {
            var request = new XMLHttpRequest();
            request.open("GET", Qt.resolvedUrl("catalog/" + name), false);
            request.send();
            verify(request.responseText !== "", name);
            return request.responseText;
        }

        // A National Library reply holding one record with these MARC fields.
        function bnReply(fields, record) {
            var marc = fields.map(function (f) {
                var subfields = f.slice(1).map(function (pair) {
                    var s = {};
                    s[pair[0]] = pair.slice(2);
                    return s;
                });
                var field = {};
                field[f[0]] = { ind1: " ", ind2: " ", subfields: subfields };
                return field;
            });
            return JSON.stringify({ bibs: [Object.assign({ marc: { fields: marc } }, record)] });
        }

        function onix(product) {
            return "<?xml version=\"1.0\"?><ONIXMessage release=\"3.0\"><Header/>" + product + "</ONIXMessage>";
        }

        function test_query_data() { return [
            { tag: "13",       text: "978-83-7579-738-1", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "10",       text: "83-204-1693-0",     kind: "isbn", isbn13: "9788320416930", isbn10: "8320416930" },
            { tag: "X",        text: "837298106x",        kind: "isbn", isbn13: "9788372981066", isbn10: "837298106X" },
            { tag: "979",      text: "9791032305690",     kind: "isbn", isbn13: "9791032305690", isbn10: "" },
            { tag: "spaces",   text: " 978 83 7579 738 1 ", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "mistyped", text: "9788375797382",     kind: "badIsbn" },
            { tag: "too short", text: "978837579738",     kind: "badIsbn" },
            { tag: "nine digits", text: "837579738",      kind: "badIsbn" },
            { tag: "label",    text: "ISBN 978-83-7579-738-1", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "label and colon", text: "ISBN: 978-83-7579-738-1", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "label 13", text: "ISBN-13: 978-83-7579-738-1.", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "label 10", text: "isbn-10 83-7579-738-3", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "label, number starting with 13", text: "ISBN 1301234567", kind: "isbn", isbn13: "9781301234561", isbn10: "1301234567" },
            { tag: "full stop", text: "978-83-7579-738-1.", kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "comma",    text: "9788375797381, ",   kind: "isbn", isbn13: "9788375797381", isbn10: "8375797383" },
            { tag: "label, mistyped", text: "ISBN 9788375797382", kind: "badIsbn" },
            { tag: "blank",    text: "   ",               kind: "empty" },
            { tag: "one comma", text: ",",                kind: "empty" },
            { tag: "commas",   text: " , ,, ",            kind: "empty" },
            { tag: "number title", text: "1984",          kind: "title" }
        ]; }

        function test_query(data) {
            var query = Lookup.parseQuery(data.text);
            compare(query.kind, data.kind);
            if (data.kind === "isbn") {
                compare(query.isbn13, data.isbn13);
                compare(query.isbn10, data.isbn10);
            }
        }

        function test_title_and_author_split_at_the_last_comma() {
            compare(Lookup.parseQuery("Solaris, Stanisław Lem").attempts,
                    [{ title: "Solaris", author: "Stanisław Lem" },
                     { title: "Solaris, Stanisław Lem", author: "" }]);
            compare(Lookup.parseQuery("Solaris").attempts, [{ title: "Solaris", author: "" }]);
            compare(Lookup.parseQuery(" Solaris, ").attempts, [{ title: "Solaris", author: "" }]);
            compare(Lookup.parseQuery("Hobbit, czyli tam i z powrotem").attempts[1],
                    { title: "Hobbit, czyli tam i z powrotem", author: "" });
        }

        function test_isbn_requests() {
            var r = Lookup.requests(Lookup.parseQuery("83-204-1693-0"));
            compare(r.map(x => x.source), ["bn", "bn", "openlibrary", "eisbn"]);
            verify(r[0].url.indexOf("isbnIssn=9788320416930") > 0);
            verify(r[1].url.indexOf("isbnIssn=8320416930") > 0);
            verify(r.every(x => x.url.indexOf("https://") === 0));
            compare(Lookup.requests(Lookup.parseQuery("9791032305690")).map(x => x.source),
                    ["bn", "openlibrary", "eisbn"]);
        }
        // Each attempt at the National Library, then Open Library once.
        function test_title_requests() {
            var r = Lookup.requests(Lookup.parseQuery("Solaris, Lem"));
            compare(r.map(x => x.source), ["bn", "bn", "openlibrary"]);
            verify(r[0].url.indexOf("title=Solaris&author=Lem") > 0);
            verify(r[0].url.indexOf("limit=50") > 0);
            verify(r[1].url.indexOf("title=Solaris%2C%20Lem") > 0);
            verify(r[1].url.indexOf("author=") < 0);
            verify(r[2].url.indexOf("search.json?q=Solaris%2C%20Lem&") > 0);
        }
        // Open Library searches the text as typed, so a comma in a title does no harm.
        function test_open_library_gets_the_whole_text() {
            var r = Lookup.requests(Lookup.parseQuery(" Hobbit, czyli tam i z powrotem "));
            compare(r.filter(x => x.source === "openlibrary").length, 1);
            var url = r[r.length - 1].url;
            verify(url.indexOf("search.json?q=Hobbit%2C%20czyli%20tam%20i%20z%20powrotem&") > 0, url);
            verify(url.indexOf("title=Hobbit") < 0 && url.indexOf("author=") < 0, url);
        }
        function test_nothing_to_ask() {
            compare(Lookup.requests(Lookup.parseQuery("")), []);
            compare(Lookup.requests(Lookup.parseQuery("9788375797382")), []);
        }
        function test_cover_addresses() {
            compare(Lookup.coverRequest("9788383181578"),
                    "https://e-isbn.pl/IsbnWeb/api.xml?isbn=9788383181578");
            compare(Lookup.openLibraryCover("9780441172719"),
                    "https://covers.openlibrary.org/b/isbn/9780441172719-L.jpg?default=false");
        }

        function test_bn_edition() {
            var e = Lookup.parse("bn", read("bn-isbn.json"), "9788375797381")[0];
            compare(e.source, "bn");
            compare(e.title, "Atomowe nawyki. Drobne zmiany, niezwykłe efekty");
            compare(e.author, "James Clear");          // not the translator
            compare(e.publisher, "Galaktyka");
            compare(e.year, 2019);
            compare(e.pages, 284);
            compare(e.language, "Polish");
            compare(e.isbn, "9788375797381");
            compare(e.genre, "Poradnik");
            compare(e.coverUrl, "");
        }

        function test_bn_title_search() {
            var list = Lookup.parse("bn", read("bn-title.json"), "");
            compare(list.map(e => e.title), ["Solaris", "Solaris", "Solaris"]);
            compare(list.map(e => e.author), ["Stanisław Lem", "Stanisław Lem", "Stanisław Lem"]);
            compare(list.map(e => e.language), ["Polish", "Other", "Polish"]);
            compare(list.map(e => e.publisher), ["Wydaw. Literackie", "Magyar Könyvklub", "Interart"]);
            compare(list.map(e => e.isbn), ["830802534X", "9635480466", "8370602819"]);
        }

        function test_bn_authors_and_title_parts() {
            var body = bnReply([
                ["100", "a=Tolkien, J. R. R.", "d=(1892-1973)"],
                ["700", "a=Nowak, Jan,", "e=Współautor"],
                ["700", "a=Kowalska, Anna.", "e=Autor"],
                ["700", "a=Skibniewska, Maria", "e=Tłumaczenie"],
                ["700", "a=Lem, Stanisław", "t=Ananke"],
                ["245", "a=Władca pierścieni.", "n=Tom 1,", "p=Drużyna Pierścienia ="],
                ["264", "b=Wydawnictwo \"Iskry\","],
                ["300", "a=2 t. ;"]
            ], { publicationYear: "[2004]", isbnIssn: "0416-5675 978-83-7579-738-1" });
            var e = Lookup.parse("bn", body, "")[0];
            compare(e.author, "J. R. R. Tolkien, Jan Nowak, Anna Kowalska");
            compare(e.title, "Władca pierścieni. Tom 1. Drużyna Pierścienia");
            compare(e.publisher, "Wydawnictwo Iskry");
            compare(e.year, 2004);
            compare(e.pages, 0);
            compare(e.language, "Polish");      // by the ISBN
            compare(e.isbn, "9788375797381");
            compare(e.genre, "");
        }

        function test_bn_record_without_a_title_is_dropped() {
            compare(Lookup.parse("bn", bnReply([["100", "a=Lem, Stanisław"]], {}), ""), []);
        }

        function test_pages_data() { return [
            { tag: "plain",    text: "284, [3] strony :", pages: 284 },
            { tag: "roman",    text: "CXXVIII, 649 s. ;", pages: 649 },
            { tag: "volumes",  text: "2 t. w 1 wol. (615 s.) :", pages: 615 },
            { tag: "unnumbered", text: "[176] stron :", pages: 176 },
            { tag: "plates",   text: "517, [3] strony, [8] stron tablic :", pages: 517 },
            { tag: "no pages", text: "2 t. ;", pages: 0 },
            { tag: "nothing",  text: "", pages: 0 }
        ]; }

        function test_pages(data) {
            compare(Lookup.pages(data.text), data.pages);
        }

        function test_open_library_edition() {
            var e = Lookup.parse("openlibrary", read("ol-isbn.json"), "9780441172719")[0];
            compare(e.source, "openlibrary");
            compare(e.title, "Dune");
            compare(e.author, "Frank Herbert");
            compare(e.publisher, "Ace");
            compare(e.year, 2020);
            compare(e.pages, 896);
            compare(e.language, "English");     // by the ISBN
            compare(e.isbn, "9780441172719");
            compare(e.coverUrl, "https://covers.openlibrary.org/b/id/15110282-L.jpg");
        }

        // The edition the search lists, not the work it belongs to.
        function test_open_library_search() {
            var list = Lookup.parse("openlibrary", read("ol-title.json"), "");
            compare(list.length, 2);
            compare(list[0].author, "Frank Herbert");
            compare(list[0].publisher, "Berkley");
            compare(list[0].year, 1978);
            compare(list[0].language, "English");
            compare(list[0].isbn, "9780425038918");
            compare(list[0].coverUrl, "https://covers.openlibrary.org/b/id/9705237-L.jpg");
            compare(list[1].title, "Dune Messiah. Book two in the Dune chronicles");
        }

        function test_eisbn_edition() {
            var e = Lookup.parse("eisbn", read("eisbn.xml"), "9788383181578")[0];
            compare(e.source, "eisbn");
            compare(e.title, "Mały Książę");
            compare(e.author, "Antoine de Saint-Exupéry");     // not the translator
            compare(e.publisher, "Wilga");
            compare(e.year, 2023);
            compare(e.language, "Polish");
            compare(e.isbn, "9788383181578");
            compare(e.coverUrl, "https://www.elibri.com.pl/attachments/eef59e54d21fda7f0021/cover-5a89657177d43853a96a951ac81423a4/original.jpg");
        }

        function test_eisbn_names_entities_and_extent() {
            var body = onix(
                "<Product datestamp=\"20250101\"><DescriptiveDetail>"
                + "<TitleDetail><TitleType>01</TitleType><TitleElement><TitleElementLevel>01</TitleElementLevel>"
                + "<TitleText>Tom &amp; Jerry &#x2013; &quot;x&quot;</TitleText><Subtitle>opowie&#347;&#263;</Subtitle>"
                + "</TitleElement></TitleDetail>"
                + "<Contributor><ContributorRole>A01</ContributorRole><PersonNameInverted>Lem, Stanisław</PersonNameInverted></Contributor>"
                + "<Extent><ExtentType>00</ExtentType><ExtentValue>323</ExtentValue><ExtentUnit>03</ExtentUnit></Extent>"
                + "</DescriptiveDetail><CollateralDetail><SupportingResource><ResourceContentType>01</ResourceContentType>"
                + "<ResourceVersion><ResourceLink>http://example.org/a.jpg</ResourceLink></ResourceVersion>"
                + "</SupportingResource></CollateralDetail><PublishingDetail><Publisher>"
                + "<PublisherName>Znak</PublisherName></Publisher></PublishingDetail></Product>");
            var e = Lookup.parse("eisbn", body, "9788375797381")[0];
            compare(e.title, "Tom & Jerry \u2013 \"x\". Opowieść");
            compare(e.author, "Stanisław Lem");
            compare(e.publisher, "Znak");
            compare(e.pages, 323);
            compare(e.year, 0);
            compare(e.language, "Polish");      // by the ISBN
            compare(e.isbn, "9788375797381");
            compare(e.coverUrl, "");            // covers only over HTTPS
        }

        // A series can be listed before the book's own title.
        function test_eisbn_title_is_not_the_series() {
            var body = onix(
                "<Product><DescriptiveDetail><TitleDetail><TitleType>01</TitleType>"
                + "<TitleElement><TitleElementLevel>02</TitleElementLevel><TitleText>Biblioteka Narodowa</TitleText></TitleElement>"
                + "<TitleElement><TitleElementLevel>01</TitleElementLevel><TitleText>Pan Tadeusz</TitleText></TitleElement>"
                + "</TitleDetail></DescriptiveDetail></Product>");
            compare(Lookup.parse("eisbn", body, "")[0].title, "Pan Tadeusz");
        }

        function test_nothing_found_data() { return [
            { tag: "bn", file: "bn-none.json" },
            { tag: "openlibrary", file: "ol-none.json" },
            { tag: "eisbn", file: "eisbn-none.xml" }
        ]; }

        function test_nothing_found(data) {
            compare(Lookup.parse(data.tag, read(data.file), "9788375797381"), []);
            compare(Lookup.parse(data.tag, "", "9788375797381"), []);
        }

        function test_unreadable_reply_data() { return [
            { tag: "web page", body: "<html>" },
            { tag: "other json", body: "{\"error\":\"busy\"}" },
            { tag: "null", body: "null" },
            { tag: "cut short", body: "<ONIXMessage release=\"3.0\"><Product><Title" }
        ]; }

        function test_unreadable_reply(data) {
            compare(Lookup.parse("bn", data.body, ""), null);
            compare(Lookup.parse("openlibrary", data.body, ""), null);
            compare(Lookup.parse("eisbn", data.body, ""), null);
        }

        function test_malformed_reply_data() { return [
            { tag: "empty record", source: "bn", body: "{\"bibs\":[null]}" },
            { tag: "numeric subfield", source: "bn",
              body: "{\"bibs\":[{\"marc\":{\"fields\":[{\"245\":{\"subfields\":[{\"a\":1984}]}}]}}]}" },
            { tag: "empty book", source: "openlibrary", body: "{\"ISBN:9780441172719\":null}" },
            { tag: "impossible character", source: "eisbn",
              body: onix("<Product><TitleDetail><TitleType>01</TitleType><TitleElement>"
                         + "<TitleElementLevel>01</TitleElementLevel><TitleText>Solaris&#x110000;</TitleText>"
                         + "</TitleElement></TitleDetail></Product>") }
        ]; }

        function test_malformed_reply(data) {
            compare(Lookup.parse(data.source, data.body, ""), null);
        }

        // An Open Library reply about this number, which states no language.
        function openLibraryBook(isbn, book) {
            var reply = {};
            reply["ISBN:" + isbn] = Object.assign({ title: "T" }, book);
            return Lookup.parse("openlibrary", JSON.stringify(reply), isbn)[0];
        }

        function test_language_by_isbn_data() { return [
            { tag: "978-0",  isbn: "9780441172719", language: "English" },
            { tag: "978-1",  isbn: "9781301234561", language: "English" },
            { tag: "978-2",  isbn: "9782070612758", language: "French" },
            { tag: "978-3",  isbn: "9783161484100", language: "German" },
            { tag: "978-4",  isbn: "9784101001012", language: "Japanese" },
            { tag: "978-5",  isbn: "9785170800001", language: "Russian" },
            { tag: "978-7",  isbn: "9787020000001", language: "Chinese" },
            { tag: "978-83", isbn: "9788375797381", language: "Polish" },
            { tag: "978-84", isbn: "9788420412146", language: "Spanish" },
            { tag: "978-88", isbn: "9788804668237", language: "Italian" },
            { tag: "978-89", isbn: "9788937460777", language: "Korean" },
            { tag: "979-8",  isbn: "9798650000001", language: "English" },
            { tag: "979-10", isbn: "9791032305690", language: "French" },
            { tag: "979-11", isbn: "9791190000001", language: "Korean" },
            { tag: "979-12", isbn: "9791220000001", language: "Italian" },
            { tag: "ten digits", isbn: "830802534X", language: "Polish" },
            { tag: "ten digits, X", isbn: "080442957X", language: "English" },
            { tag: "Hungarian", isbn: "9789635480463", language: "" },
            { tag: "Czech",  isbn: "9788020400001", language: "" },
            { tag: "979-13", isbn: "9791300000001", language: "" }
        ]; }

        function test_language_by_isbn(data) {
            compare(openLibraryBook(data.isbn, {}).language, data.language);
        }

        function test_language_by_isbn_gives_way_to_the_catalogue() {
            function listed(edition) {
                return Lookup.parse("openlibrary", JSON.stringify({ docs: [{ editions: { docs: [edition] } }] }), "")[0];
            }
            compare(listed({ title: "T", isbn: ["9780441172719"], language: ["ger"] }).language, "German");
            compare(listed({ title: "T", isbn: ["9780441172719"], language: ["swe"] }).language, "Other");
            compare(listed({ title: "T", isbn: ["9780441172719"] }).language, "English");
            compare(listed({ title: "T" }).language, "");
        }

        // The database takes 512 characters of title and author, 256 of publisher.
        function test_long_text_is_shortened() {
            var isbn = "9780441172719";
            var e = openLibraryBook(isbn, {
                title: "Diuna ".repeat(100), publishers: [{ name: "Rebis ".repeat(50) }],
                authors: Array(60).fill({ name: "Frank Herbert" })
            });
            compare(e.title, "Diuna ".repeat(85).trim());
            compare(e.publisher, "Rebis ".repeat(42).trim());
            compare(e.author, Array(34).fill("Frank Herbert").join(", "));
        }
        function test_text_at_the_limit_is_kept() {
            var e = openLibraryBook("9780441172719", {
                title: "a".repeat(512), publishers: [{ name: "b".repeat(256) }], authors: [{ name: "c".repeat(512) }]
            });
            compare([e.title.length, e.publisher.length, e.author.length], [512, 256, 512]);
        }
        function test_long_text_without_a_place_to_cut() {
            var e = openLibraryBook("9780441172719", {
                title: "a".repeat(600), publishers: [{ name: "b".repeat(300) }],
                authors: [{ name: "Frank " + "c".repeat(600) }]
            });
            compare([e.title.length, e.publisher.length], [512, 256]);
            compare(e.author, "Frank");
        }

        // Text items render markup, and <img> would be fetched whenever the book is shown.
        function test_markup_is_removed_data() { return [
            { tag: "formatting", text: "<i>Dune</i>", plain: "Dune" },
            { tag: "picture", text: "Dune <img src=\"https://example.com/p.png\">", plain: "Dune" },
            { tag: "unclosed", text: "Dune <img src=x", plain: "Dune \u2039img src=x" },
            { tag: "nested", text: "<<b>b>Dune", plain: "\u2039b\u203ADune" },
            { tag: "comparison", text: "a < b > c", plain: "a \u2039 b \u203A c" }
        ]; }
        function test_markup_is_removed(data) {
            var e = openLibraryBook("9780441172719", {
                title: data.text, authors: [{ name: data.text }], publishers: [{ name: data.text }]
            });
            compare([e.title, e.author, e.publisher], [data.plain, data.plain, data.plain]);
        }
        function test_markup_is_removed_from_genre() {
            var reply = JSON.stringify({ bibs: [{ genre: "<b>Powie\u015B\u0107</b>",
                marc: { fields: [{ "245": { subfields: [{ a: "Solaris" }] } }] } }] });
            compare(Lookup.parse("bn", reply, "")[0].genre, "Powie\u015B\u0107");
        }
        function test_markup_is_removed_from_onix() {
            function titled(text) {
                return onix("<Product><TitleDetail><TitleType>01</TitleType><TitleElement>"
                            + "<TitleElementLevel>01</TitleElementLevel><TitleText>" + text + "</TitleText>"
                            + "</TitleElement></TitleDetail></Product>");
            }
            compare(Lookup.parse("eisbn", titled("&lt;b&gt;Solaris&lt;/b&gt;"), "")[0].title, "Solaris");
            // Nothing but markup is no title.
            compare(Lookup.parse("eisbn", titled("&lt;img src=x&gt;"), ""), []);
        }

        function test_order() {
            var list = [
                { title: "a", language: "English", year: 2020 },
                { title: "b", language: "Polish", year: 0 },
                { title: "c", language: "Polish", year: 1994 },
                { title: "d", language: "", year: 0 },
                { title: "e", language: "Polish", year: 2002 },
                { title: "f", language: "German", year: 2022 }
            ];
            compare(Lookup.order(list, "Polish").map(e => e.title), ["e", "c", "b", "f", "a", "d"]);
            compare(list[0].title, "a");
        }

        readonly property var edition: ({
            source: "bn", title: "Atomowe nawyki", author: "James Clear", publisher: "Galaktyka",
            year: 2019, pages: 284, language: "Polish", isbn: "9788375797381",
            genre: "Poradnik", coverUrl: ""
        })

        function test_fill_leaves_what_is_there() {
            compare(Lookup.fill({ title: "Mine", author: " ", pageCount: 0, language: "" }, edition),
                    { author: "James Clear", publisher: "Galaktyka", publicationYear: 2019,
                      pageCount: 284, language: "Polish", isbn: "9788375797381" });
        }
        function test_fill_has_nothing_to_add_from_unknowns() {
            var bare = { title: "T", author: "", publisher: "", year: 0, pages: 0, language: "", isbn: "" };
            compare(Lookup.fill({}, bare), { title: "T" });
        }
    }
}
