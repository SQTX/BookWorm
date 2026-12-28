.pragma library

// What to ask the open catalogues and how to read what they answer. No I/O here.

var BN = "https://data.bn.org.pl/api/institutions/bibs.json?kind=ksi%C4%85%C5%BCka&";
var OPEN_LIBRARY = "https://openlibrary.org/";
var OPEN_LIBRARY_COVERS = "https://covers.openlibrary.org/b/";
var EISBN = "https://e-isbn.pl/IsbnWeb/api.xml?isbn=";

// The names the book form uses, by the three-letter codes the catalogues use.
var LANGUAGES = {
    pol: "Polish", eng: "English", ger: "German", fre: "French", spa: "Spanish",
    ita: "Italian", rus: "Russian", jpn: "Japanese", chi: "Chinese", kor: "Korean"
};

// The country or area an ISBN was issued in, which is where its language is usual.
var ISBN_LANGUAGES = [
    [/^978[01]/, "English"], [/^9782/, "French"], [/^9783/, "German"], [/^9784/, "Japanese"],
    [/^9785/, "Russian"], [/^9787/, "Chinese"], [/^97883/, "Polish"], [/^97884/, "Spanish"],
    [/^97888/, "Italian"], [/^97889/, "Korean"], [/^9798/, "English"], [/^97910/, "French"],
    [/^97911/, "Korean"], [/^97912/, "Italian"]
];

// What the database columns hold.
var MAX_TITLE = 512, MAX_AUTHOR = 512, MAX_PUBLISHER = 256;

// ── The query ──

function checkDigit13(digits) {
    var sum = 0;
    for (var i = 0; i < 12; ++i)
        sum += Number(digits[i]) * (i % 2 ? 3 : 1);
    return String((10 - sum % 10) % 10);
}

function checkDigit10(digits) {
    var sum = 0;
    for (var i = 0; i < 9; ++i)
        sum += Number(digits[i]) * (10 - i);
    var check = (11 - sum % 11) % 11;
    return check === 10 ? "X" : String(check);
}

function parseQuery(text) {
    var query = (text || "").trim();
    if (/^[\s,]*$/.test(query))
        return { kind: "empty" };

    // Pasted numbers often carry a label, typographic dashes or the end of a sentence.
    var number = query.replace(/^ISBN(?:[\s\u2010-\u2015-]?1[03](?=[\s:]))?[\s:]*/i, "")
        .replace(/[\s.,]+$/, "");
    if (/^[\d\s\u2010-\u2015-]+[Xx]?$/.test(number) && number.replace(/\D/g, "").length >= 9)
        return parseIsbn(number.replace(/[^\dXx]/g, "").toUpperCase());

    var attempts = [];
    var comma = query.lastIndexOf(",");
    if (comma >= 0) {
        var title = query.slice(0, comma).trim();
        var author = query.slice(comma + 1).trim();
        if (title !== "" && author !== "")
            attempts.push({ title: title, author: author });
        else
            query = title || author;
    }
    // The comma may belong to the title, so the whole text is tried as well.
    attempts.push({ title: query, author: "" });
    return { kind: "title", attempts: attempts };
}

function parseIsbn(digits) {
    if (/^\d{9}[\dX]$/.test(digits) && checkDigit10(digits) === digits[9]) {
        var stem = "978" + digits.slice(0, 9);
        return { kind: "isbn", isbn13: stem + checkDigit13(stem), isbn10: digits };
    }
    if (/^97[89]\d{10}$/.test(digits) && checkDigit13(digits) === digits[12]) {
        var nine = digits.slice(3, 12);
        return { kind: "isbn", isbn13: digits,
                 isbn10: digits.indexOf("978") === 0 ? nine + checkDigit10(nine) : "" };
    }
    return { kind: "badIsbn" };
}

// ── Addresses ──

function titleParameters(attempt) {
    return "title=" + encodeURIComponent(attempt.title)
           + (attempt.author ? "&author=" + encodeURIComponent(attempt.author) : "");
}

function requests(query) {
    var list = [];
    function ask(source, url) { list.push({ source: source, url: url }); }

    if (query.kind === "isbn") {
        // The National Library matches literally, and older books only by ten digits.
        ask("bn", BN + "isbnIssn=" + query.isbn13);
        if (query.isbn10)
            ask("bn", BN + "isbnIssn=" + query.isbn10);
        ask("openlibrary", OPEN_LIBRARY + "api/books?bibkeys=ISBN:" + query.isbn13 + "&format=json&jscmd=data");
        ask("eisbn", coverRequest(query.isbn13));
    } else if (query.kind === "title") {
        query.attempts.forEach(function (attempt) {
            ask("bn", BN + titleParameters(attempt) + "&limit=50");
        });
        // The last attempt is the whole text; Open Library sorts title from author itself.
        var whole = query.attempts[query.attempts.length - 1].title;
        ask("openlibrary", OPEN_LIBRARY + "search.json?q=" + encodeURIComponent(whole)
                           + "&fields=title,author_name,cover_i,language,editions,editions.*&limit=20");
    }
    return list;
}

function coverRequest(isbn) {
    return EISBN + isbn;
}

// Without default=false a missing cover comes back as a blank picture.
function openLibraryCover(isbn) {
    return OPEN_LIBRARY_COVERS + "isbn/" + isbn + "-L.jpg?default=false";
}

// ── Replies ──

function edition(source, fields) {
    var e = Object.assign({ source: source, title: "", author: "", publisher: "", year: 0, pages: 0,
                            language: "", isbn: "", genre: "", coverUrl: "" }, fields);
    e.title = shorten(plain(e.title), MAX_TITLE, " ");
    e.author = shorten(plain(e.author), MAX_AUTHOR, ", ");
    e.publisher = shorten(plain(e.publisher), MAX_PUBLISHER, " ");
    e.genre = plain(e.genre);
    e.language = e.language || languageByIsbn(e.isbn);
    return e;
}

// Without markup: anyone may edit a catalogue, and a Text renders what looks like HTML,
// even fetching its pictures. Angle brackets that are no tag become look-alikes.
function plain(text) {
    return String(text).replace(/<\/?[a-z!][^<>]*>/gi, "")
        .replace(/</g, "\u2039").replace(/>/g, "\u203A").trim();
}

// At most `max` characters, cut before a separator; then at a word; then anywhere.
function shorten(text, max, separator) {
    if (text.length <= max)
        return text;
    var cut = text.lastIndexOf(separator, max);
    if (cut <= 0)
        cut = text.lastIndexOf(" ", max);
    return text.slice(0, cut > 0 ? cut : max).replace(/[\s,:;]+$/, "");
}

function languageByIsbn(isbn) {
    var number = isbn.length === 10 ? "978" + isbn : isbn;
    var group = ISBN_LANGUAGES.find(function (entry) { return entry[0].test(number); });
    return group ? group[1] : "";
}

// Editions; [] when the catalogue has none; null when its reply cannot be read.
function parse(source, body, isbn) {
    // A reply of an unexpected shape can fail anywhere on the way.
    try {
        return read(source, body, isbn);
    } catch (e) {
        return null;
    }
}

function read(source, body, isbn) {
    if ((body || "").trim() === "")
        return [];
    var list;
    if (source === "eisbn") {
        list = parseOnix(body, isbn);
    } else {
        var data = JSON.parse(body);
        if (!data || typeof data !== "object")
            return null;
        list = source === "bn" ? parseBn(data, isbn) : parseOpenLibrary(data, isbn);
    }
    return list && list.filter(function (e) { return e.title !== ""; });
}

function language(code) {
    if (!/^[a-z]{3}$/.test(code || "") || /^(und|mul|zxx)$/.test(code))
        return "";
    return LANGUAGES[code] || "Other";
}

function year(text) {
    var m = /\d{4}/.exec(text || "");
    return m ? Number(m[0]) : 0;
}

// The number searched for, else the first 13-digit one listed, else the first.
function pickIsbn(searched, listed) {
    var numbers = listed.map(function (n) { return n.replace(/-/g, "").toUpperCase(); })
        .filter(function (n) { return /^(\d{9}[\dX]|\d{13})$/.test(n); });
    return searched || numbers.find(function (n) { return n.length === 13; }) || numbers[0] || "";
}

function joinTitle(parts) {
    return parts.map(function (part) { return (part || "").replace(/[\s\/:;=,.]+$/, "").trim(); })
        .filter(function (part) { return part !== ""; })
        .map(function (part, i) { return i ? part.charAt(0).toUpperCase() + part.slice(1) : part; })
        .join(". ");
}

// ── National Library (MARC) ──

// Every field with this tag, each as a list of [code, value].
function marcFields(record, tag) {
    var fields = (record.marc && record.marc.fields) || [];
    return fields.filter(function (f) { return f[tag] !== undefined; }).map(function (f) {
        return (f[tag].subfields || []).map(function (s) {
            var code = Object.keys(s)[0];
            return [code, s[code]];
        });
    });
}

function subfields(field, code) {
    return (field || []).filter(function (s) { return s[0] === code; })
        .map(function (s) { return s[1]; });
}

function subfield(record, tags, code) {
    for (var i = 0; i < tags.length; ++i) {
        var fields = marcFields(record, tags[i]);
        for (var j = 0; j < fields.length; ++j) {
            var values = subfields(fields[j], code);
            if (values.length)
                return values[0];
        }
    }
    return "";
}

// "Lem, Stanisław" → "Stanisław Lem".
function personName(text) {
    var name = (text || "").trim().replace(/[,;:]+$/, "")
        .replace(/([^\s.]{2})\.$/, "$1");       // initials keep their full stop
    var comma = name.indexOf(",");
    return comma < 0 ? name : (name.slice(comma + 1).trim() + " " + name.slice(0, comma).trim()).trim();
}

function bnAuthors(record) {
    var fields = marcFields(record, "100").concat(marcFields(record, "700").filter(function (field) {
        return subfields(field, "e").some(function (role) { return /^(Autor|Współaut)/.test(role); });
    }));
    var names = [];
    fields.forEach(function (field) {
        var name = personName(subfields(field, "a")[0]);
        if (name !== "" && names.indexOf(name) < 0)
            names.push(name);
    });
    return names.join(", ");
}

function publisherName(text) {
    var name = text.replace(/["„”«»]/g, "").replace(/[\s,:;\/]+$/, "").trim();
    return /s\.\s?n\./.test(name) ? "" : name;          // "[s.n.]": publisher unknown
}

// "284, [3] strony" → 284. Bracketed numbers count pages that carry no number.
function pages(text) {
    var s = text || "";
    if (!/\bs\.|str/.test(s))
        return 0;
    function largest(part) {
        return Math.max.apply(null, [0].concat((part.match(/\d+/g) || []).map(Number)));
    }
    var numbered = largest(s.replace(/\[[^\]]*\]/g, " "));
    if (numbered)
        return numbered;
    var bracketed = /\[\s*(\d+)/.exec(s);
    return bracketed ? Number(bracketed[1]) : 0;
}

function parseBn(data, isbn) {
    if (!Array.isArray(data.bibs))
        return null;
    return data.bibs.map(function (record) {
        var title = marcFields(record, "245")[0];
        if (!subfields(title, "a").length)
            return edition("bn", {});
        var fixed = ((record.marc.fields.find(function (f) { return f["008"]; }) || {})["008"]) || "";
        return edition("bn", {
            title: joinTitle(["a", "n", "p", "b"].reduce(function (all, code) {
                return all.concat(subfields(title, code));
            }, [])),
            author: bnAuthors(record),
            publisher: publisherName(subfield(record, ["264", "260"], "b")),
            year: year(record.publicationYear),
            pages: pages(subfield(record, ["300"], "a")),
            language: language(fixed.slice(35, 38)),
            isbn: pickIsbn(isbn, (record.isbnIssn || "").split(/\s+/)),
            genre: record.genre || ""
        });
    });
}

// ── Open Library ──

function parseOpenLibrary(data, isbn) {
    if (Array.isArray(data.docs)) {
        var found = [];
        data.docs.forEach(function (work) {
            var listed = work.editions && work.editions.docs && work.editions.docs[0];
            if (!listed)
                return;
            found.push(edition("openlibrary", {
                title: joinTitle([listed.title, listed.subtitle]),
                author: (work.author_name || []).join(", "),
                publisher: (listed.publisher || [])[0] || "",
                year: (listed.publish_year || [])[0] || 0,
                pages: listed.number_of_pages || 0,
                language: language((listed.language || [])[0]),
                isbn: pickIsbn(isbn, listed.isbn || []),
                coverUrl: listed.cover_i ? OPEN_LIBRARY_COVERS + "id/" + listed.cover_i + "-L.jpg" : ""
            }));
        });
        return found;
    }

    // api/books: one entry per number asked about, none when it is unknown.
    var keys = Object.keys(data);
    if (!keys.every(function (key) { return key.indexOf("ISBN:") === 0; }))
        return null;
    return keys.map(function (key) {
        var book = data[key];
        var numbers = book.identifiers || {};
        function names(list) { return (list || []).map(function (item) { return item.name; }); }
        return edition("openlibrary", {
            title: joinTitle([book.title, book.subtitle]),
            author: names(book.authors).join(", "),
            publisher: names(book.publishers)[0] || "",
            year: year(book.publish_date),
            pages: book.number_of_pages || 0,
            isbn: pickIsbn(isbn, (numbers.isbn_13 || []).concat(numbers.isbn_10 || [])),
            coverUrl: (book.cover && book.cover.large) || ""
        });
    });
}

// ── e-ISBN (ONIX 3.0) ──

// QML has no XML parser; the few elements needed are picked out by name.
function elements(xml, name) {
    var pattern = new RegExp("<" + name + "(?:\\s[^>]*)?>([\\s\\S]*?)</" + name + ">", "g");
    var found = [], m;
    while ((m = pattern.exec(xml)) !== null)
        found.push(m[1]);
    return found;
}

function element(xml, name) {
    return elements(xml, name)[0] || "";
}

function decode(text) {
    var named = { amp: "&", lt: "<", gt: ">", quot: "\"", apos: "'" };
    return text.replace(/&(#x[0-9a-fA-F]+|#\d+|amp|lt|gt|quot|apos);/g, function (all, entity) {
        if (entity[0] !== "#")
            return named[entity];
        var code = entity[1] === "x" ? parseInt(entity.slice(2), 16) : Number(entity.slice(1));
        return String.fromCodePoint(code);
    }).trim();
}

function value(xml, name) {
    return decode(element(xml, name));
}

// The first block called `name` whose `key` element says `wanted`.
function block(xml, name, key, wanted) {
    return elements(xml, name).find(function (b) { return value(b, key) === wanted; }) || "";
}

function parseOnix(body, isbn) {
    if (!/<ONIXMessage[\s>][\s\S]*<\/ONIXMessage>/.test(body))
        return null;
    var product = element(body, "Product");
    // Level 01 is the book itself; a series it belongs to has a level of its own.
    var title = block(block(product, "TitleDetail", "TitleType", "01"),
                      "TitleElement", "TitleElementLevel", "01");
    if (value(title, "TitleText") === "")
        return [];

    var authors = elements(product, "Contributor")
        .filter(function (c) { return value(c, "ContributorRole") === "A01"; })
        // Some publishers write "First Last" here; only a comma tells the order.
        .map(function (c) { return personName(value(c, "PersonNameInverted") || value(c, "PersonName")); })
        .filter(function (name) { return name !== ""; });
    var extent = elements(product, "Extent").find(function (e) {
        return /^(00|06|11)$/.test(value(e, "ExtentType")) && value(e, "ExtentUnit") === "03";
    }) || "";
    var cover = value(block(product, "SupportingResource", "ResourceContentType", "01"), "ResourceLink");

    return [edition("eisbn", {
        title: joinTitle([value(title, "TitleText"), value(title, "Subtitle")]),
        author: authors.join(", "),
        publisher: publisherName(value(product, "ImprintName") || value(product, "PublisherName")),
        year: year(value(block(product, "PublishingDate", "PublishingDateRole", "01"), "Date")),
        pages: Number(value(extent, "ExtentValue")) || 0,
        language: language(value(block(product, "Language", "LanguageRole", "01"), "LanguageCode")),
        isbn: pickIsbn(isbn, [value(block(product, "ProductIdentifier", "ProductIDType", "15"), "IDValue")]),
        coverUrl: cover.indexOf("https://") === 0 ? cover : ""
    })];
}

// ── Choosing and filling ──

// That language first, then the newest; unknown years last.
function order(editions, wanted) {
    return editions.map(function (e, index) { return { e: e, index: index }; })
        .sort(function (a, b) {
            return (b.e.language === wanted) - (a.e.language === wanted)
                   || b.e.year - a.e.year
                   || a.index - b.index;
        })
        .map(function (item) { return item.e; });
}

// What the edition can add: only fields still empty in `current`.
function fill(current, found) {
    var offered = {
        title: found.title, author: found.author, publisher: found.publisher,
        publicationYear: found.year, pageCount: found.pages,
        language: found.language, isbn: found.isbn
    };
    var result = {};
    Object.keys(offered).forEach(function (key) {
        var there = current[key];
        if (offered[key] && (!there || String(there).trim() === ""))
            result[key] = offered[key];
    });
    return result;
}
